#include "DashboardWindow.h"
#include "Widgets.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTime>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace {

constexpr int kRefreshMinutes = 10;

const char *kStyle = R"(
QLabel { color: #e6edf3; }
QLabel#name { font-size: 17px; font-weight: 600; }
QLabel#muted { color: #8b949e; font-size: 11px; }
QLabel#login { color: #8b949e; font-size: 12px; }
QLabel#section { font-size: 13px; font-weight: 600; }
QLabel#error { color: #f85149; font-size: 11px; }
QToolButton {
    color: #8b949e; background: transparent; border: 1px solid transparent;
    border-radius: 6px; font-size: 15px; padding: 1px 6px;
}
QToolButton:hover { background: #21262d; border-color: #30363d; color: #e6edf3; }
QToolButton:disabled { color: #484f58; }
QToolButton::menu-indicator { image: none; width: 0; }
QToolButton#sortBtn {
    color: #8b949e; background: transparent; border: 1px solid #30363d;
    border-radius: 5px; font-size: 11px; padding: 2px 8px;
}
QToolButton#sortBtn:hover { color: #e6edf3; background: #21262d; }
QToolButton#sortBtn:checked { color: #e6edf3; background: #21262d; border-color: #58a6ff; }
QMenu { background: #161b22; color: #e6edf3; border: 1px solid #30363d; padding: 4px; }
QMenu::item { padding: 5px 20px 5px 20px; border-radius: 4px; }
QMenu::item:selected { background: #1f6feb; }
QMenu::separator { height: 1px; background: #30363d; margin: 4px 6px; }
)";

QPixmap circular(const QPixmap &src, int size, qreal dpr)
{
    const int px = int(size * dpr);
    QPixmap out(px, px);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath path;
    path.addEllipse(0, 0, px, px);
    p.setClipPath(path);
    p.drawPixmap(0, 0, src.scaled(px, px, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    p.end();
    out.setDevicePixelRatio(dpr);
    return out;
}

QIcon trayIcon()
{
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    p.drawRoundedRect(QRectF(6, 6, 52, 52), 12, 12);
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    // Small contribution grid cut out of the square
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            if ((r + c) % 2 == 0 || r == 1)
                p.drawRoundedRect(QRectF(14 + c * 13, 14 + r * 13, 10, 10), 2, 2);
    p.end();
    QIcon icon(pm);
    icon.setIsMask(true);
    return icon;
}

QLabel *makeLabel(const QString &objectName, QWidget *parent, const QString &text = {})
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(objectName);
    return l;
}

QHBoxLayout *sectionHeader(const QString &title, QLabel *right, QWidget *parent)
{
    auto *h = new QHBoxLayout;
    h->setContentsMargins(0, 4, 0, 0);
    h->addWidget(makeLabel("section", parent, title));
    h->addStretch();
    if (right)
        h->addWidget(right);
    return h;
}

} // namespace

DashboardWindow::DashboardWindow(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("GitHub Widget");
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedWidth(440);
    setStyleSheet(QString::fromLatin1(kStyle));

    buildUi();
    buildMenu();
    buildTray();
    restorePosition();
    setStayOnTop(QSettings().value("ui/stayOnTop", false).toBool());

    connect(&m_client, &GitHubClient::dataReady, this, &DashboardWindow::onData);
    connect(&m_client, &GitHubClient::avatarReady, this, &DashboardWindow::onAvatar);
    connect(&m_client, &GitHubClient::failed, this, &DashboardWindow::onError);

    m_autoRefresh.setInterval(kRefreshMinutes * 60 * 1000);
    connect(&m_autoRefresh, &QTimer::timeout, this, &DashboardWindow::refresh);
}

void DashboardWindow::start()
{
    setStatus(tr("正在读取 Token…"));
    QTimer::singleShot(0, this, [this] {
        m_client.setToken(GitHubClient::discoverToken());
        refresh();
        m_autoRefresh.start();
    });
}

void DashboardWindow::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 12);
    root->setSpacing(10);

    // Header
    auto *header = new QHBoxLayout;
    header->setSpacing(12);
    m_avatar = new QLabel(this);
    m_avatar->setFixedSize(56, 56);
    m_avatar->setStyleSheet("background: #21262d; border-radius: 28px;");
    header->addWidget(m_avatar, 0, Qt::AlignTop);

    auto *who = new QVBoxLayout;
    who->setSpacing(1);
    m_name = makeLabel("name", this, tr("GitHub"));
    m_login = makeLabel("login", this, tr("加载中…"));
    m_bio = makeLabel("muted", this);
    m_bio->setWordWrap(true);
    m_bio->hide();
    who->addWidget(m_name);
    who->addWidget(m_login);
    who->addWidget(m_bio);
    who->addStretch();
    header->addLayout(who, 1);

    m_refreshBtn = new QToolButton(this);
    m_refreshBtn->setText("↻");
    m_refreshBtn->setStyleSheet("font-size: 18px;");
    m_refreshBtn->setToolTip(tr("刷新"));
    connect(m_refreshBtn, &QToolButton::clicked, this, &DashboardWindow::refresh);
    m_menuBtn = new QToolButton(this);
    m_menuBtn->setText("⋯");
    m_menuBtn->setToolTip(tr("菜单"));
    m_menuBtn->setPopupMode(QToolButton::InstantPopup);
    header->addWidget(m_refreshBtn, 0, Qt::AlignTop);
    header->addWidget(m_menuBtn, 0, Qt::AlignTop);
    root->addLayout(header);

    // Stat cards
    auto *grid = new QGridLayout;
    grid->setSpacing(8);
    const struct { const char *title; const char *color; } cards[6] = {
        {"仓库", "#58a6ff"},      {"获得 Star", "#e3b341"}, {"被 Fork", "#a371f7"},
        {"Followers", "#3fb950"}, {"Following", "#db61a2"}, {"年度贡献", "#f0883e"},
    };
    for (int i = 0; i < 6; ++i) {
        m_cards[i] = new StatCard(tr(cards[i].title), QColor(cards[i].color), this);
        grid->addWidget(m_cards[i], i / 3, i % 3);
    }
    root->addLayout(grid);
    m_breakdown = makeLabel("muted", this, " ");
    root->addWidget(m_breakdown);

    // Contribution heatmap
    m_heatTotal = makeLabel("muted", this);
    root->addLayout(sectionHeader(tr("贡献热力图"), m_heatTotal, this));
    m_heat = new HeatmapWidget(this);
    root->addWidget(m_heat);
    m_activity = makeLabel("muted", this, " ");
    m_activity->setWordWrap(true);
    root->addWidget(m_activity);

    // Languages
    root->addLayout(sectionHeader(tr("语言分布"), makeLabel("muted", this, tr("按仓库主语言统计")), this));
    m_lang = new LanguageBar(this);
    root->addWidget(m_lang);

    // Top repos
    m_sortByRecent = (QSettings().value("ui/repoSort", "stars").toString() == "recent");
    auto *repoHeader = new QHBoxLayout;
    repoHeader->setContentsMargins(0, 4, 0, 0);
    repoHeader->setSpacing(6);
    m_repoTitle = makeLabel("section", this, m_sortByRecent ? tr("最近活跃") : tr("热门仓库"));
    repoHeader->addWidget(m_repoTitle);
    repoHeader->addStretch();

    auto makeSortBtn = [this](const QString &text, bool recent) {
        auto *btn = new QToolButton(this);
        btn->setObjectName("sortBtn");
        btn->setText(text);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setChecked(m_sortByRecent == recent);
        connect(btn, &QToolButton::clicked, this, [this, recent] { setRepoSort(recent); });
        return btn;
    };
    m_sortStarBtn = makeSortBtn(tr("按 Star"), false);
    m_sortRecentBtn = makeSortBtn(tr("最新活跃"), true);
    repoHeader->addWidget(m_sortStarBtn);
    repoHeader->addWidget(m_sortRecentBtn);
    root->addLayout(repoHeader);

    m_repoBox = new QVBoxLayout;
    m_repoBox->setSpacing(0);
    root->addLayout(m_repoBox);

    // Footer
    m_status = makeLabel("muted", this);
    m_status->setWordWrap(true);
    root->addSpacing(2);
    root->addWidget(m_status);

    fitHeight();
}

void DashboardWindow::buildMenu()
{
    m_menu = new QMenu(this);
    m_menu->addAction(tr("立即刷新"), this, &DashboardWindow::refresh);
    m_menu->addAction(tr("打开 GitHub 主页"), this, [this] {
        QDesktopServices::openUrl(QUrl(m_profileUrl.isEmpty() ? "https://github.com" : m_profileUrl));
    });
    m_menu->addSeparator();
    m_topAction = m_menu->addAction(tr("窗口置顶"));
    m_topAction->setCheckable(true);
    connect(m_topAction, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("ui/stayOnTop", on);
        setStayOnTop(on);
    });
    m_menu->addAction(tr("设置 Token…"), this, &DashboardWindow::promptForToken);
    m_menu->addSeparator();
    m_menu->addAction(tr("隐藏"), this, &QWidget::hide);
    m_menu->addAction(tr("退出"), qApp, &QApplication::quit);
    m_menuBtn->setMenu(m_menu);
}

void DashboardWindow::buildTray()
{
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return;
    m_tray = new QSystemTrayIcon(trayIcon(), this);
    m_tray->setToolTip("GitHub Widget");
    auto *menu = new QMenu(this);
    menu->addAction(tr("显示 / 隐藏"), this, [this] {
        if (isVisible()) {
            hide();
        } else {
            show();
            raise();
            activateWindow();
        }
    });
    menu->addAction(tr("立即刷新"), this, &DashboardWindow::refresh);
    menu->addSeparator();
    menu->addAction(tr("退出"), qApp, &QApplication::quit);
    m_tray->setContextMenu(menu);
    m_tray->show();
}

void DashboardWindow::restorePosition()
{
    const QPoint saved = QSettings().value("ui/pos", QPoint(-99999, -99999)).toPoint();
    if (QGuiApplication::screenAt(saved + QPoint(40, 40))) {
        move(saved);
        return;
    }
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    move(avail.right() - width() - 24, avail.top() + 24);
}

void DashboardWindow::setStayOnTop(bool on)
{
    if (m_topAction && m_topAction->isChecked() != on) {
        const QSignalBlocker b(m_topAction);
        m_topAction->setChecked(on);
    }
    const bool wasVisible = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, on);
    if (wasVisible)
        show();
}

void DashboardWindow::refresh()
{
    if (m_client.isBusy())
        return;
    m_refreshBtn->setEnabled(false);
    setStatus(tr("正在从 GitHub 获取数据…"));
    m_client.refresh();
}

void DashboardWindow::promptForToken()
{
    bool ok = false;
    const QString t = QInputDialog::getText(nullptr, tr("设置 GitHub Token"),
                                            tr("Personal Access Token（需 repo、read:user 权限）："),
                                            QLineEdit::Password, {}, &ok).trimmed();
    if (!ok || t.isEmpty())
        return;
    QSettings().setValue("auth/token", t);
    m_client.setToken(t);
    refresh();
}

void DashboardWindow::fitHeight()
{
    QLayout *l = layout();
    l->activate();
    const int h = l->hasHeightForWidth() ? l->totalHeightForWidth(width()) : l->totalSizeHint().height();
    setFixedHeight(h);
}

void DashboardWindow::setStatus(const QString &text, bool error)
{
    m_status->setObjectName(error ? "error" : "muted");
    m_status->style()->unpolish(m_status);
    m_status->style()->polish(m_status);
    m_status->setText(text);
}

void DashboardWindow::setRepoSort(bool byRecent)
{
    m_sortByRecent = byRecent;
    QSettings().setValue("ui/repoSort", byRecent ? "recent" : "stars");
    m_sortStarBtn->setChecked(!byRecent);
    m_sortRecentBtn->setChecked(byRecent);
    m_repoTitle->setText(byRecent ? tr("最近活跃") : tr("热门仓库"));
    if (m_hasData) {
        rebuildRepoList();
        QTimer::singleShot(0, this, &DashboardWindow::fitHeight);
    }
}

void DashboardWindow::rebuildRepoList()
{
    while (QLayoutItem *item = m_repoBox->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    QVector<RepoInfo> list;
    list.reserve(m_repos.size());
    for (const RepoInfo &r : m_repos) {
        if (!r.isFork)
            list.append(r);
    }
    if (m_sortByRecent) {
        std::stable_sort(list.begin(), list.end(), [](const RepoInfo &a, const RepoInfo &b) {
            if (a.activeAt() != b.activeAt())
                return a.activeAt() > b.activeAt();
            return a.stars > b.stars;
        });
    } else {
        std::stable_sort(list.begin(), list.end(), [](const RepoInfo &a, const RepoInfo &b) {
            if (a.stars != b.stars)
                return a.stars > b.stars;
            return a.activeAt() > b.activeAt();
        });
    }
    const int limit = std::min<int>(5, list.size());
    for (int i = 0; i < limit; ++i)
        m_repoBox->addWidget(new RepoItem(list[i], m_sortByRecent, this));
    if (limit == 0)
        m_repoBox->addWidget(makeLabel("muted", this, tr("暂无仓库")));
}

void DashboardWindow::onData(const GitHubData &d)
{
    m_hasData = true;
    m_refreshBtn->setEnabled(true);
    m_profileUrl = d.htmlUrl;

    m_name->setText(d.name.isEmpty() ? d.login : d.name);
    m_login->setText("@" + d.login);
    m_bio->setText(d.bio);
    m_bio->setVisible(!d.bio.trimmed().isEmpty());

    const int values[6] = {d.totalRepos, d.totalStars, d.totalForks,
                           d.followers,  d.following,  d.totalContributions};
    for (int i = 0; i < 6; ++i)
        m_cards[i]->setValue(values[i]);

    m_breakdown->setText(tr("公开 %1  ·  私有 %2  ·  Fork %3  ·  原创 %4  ·  已归档 %5")
                             .arg(d.publicRepos).arg(d.privateRepos).arg(d.forkRepos)
                             .arg(d.totalRepos - d.forkRepos).arg(d.archivedRepos));

    const QLocale en(QLocale::English);
    m_heatTotal->setText(tr("过去一年 %1 次贡献").arg(en.toString(d.totalContributions)));
    m_heat->setWeeks(d.weeks);

    QString best = tr("暂无");
    if (d.bestDay.count > 0)
        best = tr("%1（%2 次）").arg(d.bestDay.date.toString("M月d日")).arg(d.bestDay.count);
    m_activity->setText(tr("🔥 当前连续 %1 天  ·  最长连续 %2 天  ·  最活跃 %3\n"
                           "Commit %4  ·  PR %5  ·  Issue %6  ·  Code Review %7")
                            .arg(d.currentStreak).arg(d.longestStreak).arg(best)
                            .arg(en.toString(d.commits)).arg(en.toString(d.pullRequests))
                            .arg(en.toString(d.issues)).arg(en.toString(d.reviews)));

    // Languages (own repos only)
    QMap<QString, LangSlice> langs;
    for (const RepoInfo &r : d.repos) {
        if (r.isFork || r.language.isEmpty())
            continue;
        auto &s = langs[r.language];
        s.name = r.language;
        s.color = r.languageColor;
        s.count++;
    }
    QVector<LangSlice> slices = langs.values().toVector();
    std::sort(slices.begin(), slices.end(), [](const LangSlice &a, const LangSlice &b) { return a.count > b.count; });
    if (slices.size() > 9) {
        LangSlice other{tr("其他"), QColor("#6e7681"), 0};
        for (int i = 8; i < slices.size(); ++i)
            other.count += slices[i].count;
        slices.resize(8);
        slices.append(other);
    }
    m_lang->setSlices(slices);

    // Top repos
    m_repos = d.repos;
    rebuildRepoList();

    setStatus(tr("更新于 %1  ·  每 %2 分钟自动刷新  ·  右键查看更多选项")
                  .arg(QTime::currentTime().toString("HH:mm:ss")).arg(kRefreshMinutes));

    if (m_tray)
        m_tray->setToolTip(tr("GitHub @%1\n★ %2  ·  过去一年 %3 次贡献")
                               .arg(d.login).arg(d.totalStars).arg(d.totalContributions));

    QTimer::singleShot(0, this, &DashboardWindow::fitHeight);

    if (!m_snapshotPath.isEmpty()) {
        QTimer::singleShot(1800, this, [this] {
            grab().save(m_snapshotPath);
            qApp->quit();
        });
    }
}

void DashboardWindow::onAvatar(const QPixmap &pm)
{
    m_avatar->setStyleSheet({});
    m_avatar->setPixmap(circular(pm, 56, devicePixelRatioF()));
}

void DashboardWindow::onError(const QString &msg)
{
    m_refreshBtn->setEnabled(true);
    setStatus(m_hasData ? tr("刷新失败：%1（显示的是上次的数据）").arg(msg) : msg, true);
    if (!m_hasData)
        m_login->setText(tr("未连接"));
    QTimer::singleShot(0, this, &DashboardWindow::fitHeight);
    if (!m_snapshotPath.isEmpty()) {
        grab().save(m_snapshotPath);
        qApp->quit();
    }
}

void DashboardWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Theme::Border, 1));
    p.setBrush(Theme::Bg);
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
}

void DashboardWindow::mousePressEvent(QMouseEvent *e)
{
    // Drag anywhere on the background to move the widget.
    if (e->button() == Qt::LeftButton && windowHandle())
        windowHandle()->startSystemMove();
}

void DashboardWindow::contextMenuEvent(QContextMenuEvent *e)
{
    m_menu->exec(e->globalPos());
}

void DashboardWindow::moveEvent(QMoveEvent *)
{
    if (isVisible())
        QSettings().setValue("ui/pos", pos());
}

void DashboardWindow::closeEvent(QCloseEvent *e)
{
    if (m_tray && m_tray->isVisible()) {
        hide();
        e->ignore();
    } else {
        e->accept();
        qApp->quit();
    }
}
