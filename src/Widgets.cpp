#include "Widgets.h"

#include <QDesktopServices>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QVariantAnimation>
#include <algorithm>
#include <cmath>

namespace {
QFont pixelFont(const QFont &base, int px, bool bold = false)
{
    QFont f = base;
    f.setPixelSize(px);
    f.setBold(bold);
    return f;
}
QString fmtNum(qint64 n) { return QLocale(QLocale::English).toString(n); }

QString fmtRelativeTime(const QDateTime &dt)
{
    if (!dt.isValid())
        return QStringLiteral("—");
    const qint64 secs = std::max<qint64>(0, dt.secsTo(QDateTime::currentDateTimeUtc()));
    if (secs < 60)
        return QStringLiteral("刚刚");
    if (secs < 3600)
        return QStringLiteral("%1分钟前").arg(secs / 60);
    if (secs < 86400)
        return QStringLiteral("%1小时前").arg(secs / 3600);
    const qint64 days = secs / 86400;
    if (days < 30)
        return QStringLiteral("%1天前").arg(days);
    if (days < 365)
        return QStringLiteral("%1个月前").arg(days / 30);
    return QStringLiteral("%1年前").arg(days / 365);
}
} // namespace

// ───────────────────────────── StatCard ─────────────────────────────

StatCard::StatCard(const QString &title, const QColor &accent, QWidget *parent)
    : QWidget(parent), m_title(title), m_accent(accent), m_anim(new QVariantAnimation(this))
{
    m_anim->setDuration(900);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_shown = v.toDouble();
        update();
    });
    setMinimumSize(110, 64);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void StatCard::setValue(int value)
{
    const double from = m_hasValue ? m_shown : 0.0;
    m_hasValue = true;
    m_anim->stop();
    m_anim->setStartValue(from);
    m_anim->setEndValue(double(value));
    m_anim->start();
}

void StatCard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(Theme::Border, 1));
    p.setBrush(Theme::Card);
    p.drawRoundedRect(r, 10, 10);

    p.setPen(Qt::NoPen);
    p.setBrush(m_accent);
    p.drawEllipse(QPointF(15, 17), 3.5, 3.5);

    p.setFont(pixelFont(font(), 11));
    p.setPen(Theme::Muted);
    p.drawText(QRectF(25, 7, width() - 30, 20), Qt::AlignLeft | Qt::AlignVCenter, m_title);

    p.setFont(pixelFont(font(), 22, true));
    p.setPen(Theme::Text);
    const QString txt = m_hasValue ? fmtNum(std::llround(m_shown)) : QStringLiteral("—");
    p.drawText(QRectF(12, 28, width() - 24, 30), Qt::AlignLeft | Qt::AlignVCenter, txt);
}

// ──────────────────────────── HeatmapWidget ────────────────────────────

namespace {
constexpr int kLeft = 20;
constexpr int kTop = 15;
const QColor kLevels[5] = {QColor("#161b22"), QColor("#0e4429"), QColor("#006d32"),
                           QColor("#26a641"), QColor("#39d353")};
} // namespace

HeatmapWidget::HeatmapWidget(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    QSizePolicy sp(QSizePolicy::Expanding, QSizePolicy::Preferred);
    sp.setHeightForWidth(true);
    setSizePolicy(sp);
}

void HeatmapWidget::setWeeks(const QVector<QVector<ContributionDay>> &weeks)
{
    m_weeks = weeks;
    m_max = 0;
    QVector<int> nonZero;
    for (const auto &w : m_weeks)
        for (const auto &d : w)
            if (d.count > 0) {
                nonZero.append(d.count);
                m_max = std::max(m_max, d.count);
            }
    // Quartile thresholds, like GitHub, so a single outlier day doesn't flatten the map.
    std::sort(nonZero.begin(), nonZero.end());
    for (int i = 0; i < 3; ++i)
        m_thresholds[i] = nonZero.isEmpty() ? 0 : nonZero[int((nonZero.size() - 1) * (i + 1) / 4.0)];
    updateGeometry();
    update();
}

int HeatmapWidget::weekCount() const { return m_weeks.isEmpty() ? 53 : int(m_weeks.size()); }

int HeatmapWidget::heightForWidth(int w) const
{
    const double s = (w - kLeft) / double(weekCount());
    return kTop + int(std::ceil(7 * s)) + 1;
}

double HeatmapWidget::step() const
{
    return std::min((width() - kLeft) / double(weekCount()), (height() - kTop - 1) / 7.0);
}

QRectF HeatmapWidget::cellRect(int week, int row) const
{
    const double s = step();
    const double gap = std::max(1.5, s * 0.2);
    return QRectF(kLeft + week * s, kTop + row * s, s - gap, s - gap);
}

int HeatmapWidget::level(int c) const
{
    if (c <= 0 || m_max <= 0)
        return 0;
    if (c <= m_thresholds[0])
        return 1;
    if (c <= m_thresholds[1])
        return 2;
    if (c <= m_thresholds[2])
        return 3;
    return 4;
}

const ContributionDay *HeatmapWidget::dayAt(int week, int row) const
{
    if (week < 0 || week >= m_weeks.size())
        return nullptr;
    for (const auto &d : m_weeks[week])
        if (d.date.dayOfWeek() % 7 == row)
            return &d;
    return nullptr;
}

void HeatmapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double s = step();

    p.setFont(pixelFont(font(), 9));
    p.setPen(Theme::Muted);
    const QStringList wd = {"", "一", "", "三", "", "五", ""};
    for (int row = 1; row < 7; row += 2)
        p.drawText(QRectF(0, kTop + row * s - 3, kLeft - 5, s + 4), Qt::AlignRight | Qt::AlignVCenter, wd[row]);

    if (m_weeks.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(kLevels[0]);
        for (int w = 0; w < 53; ++w)
            for (int r = 0; r < 7; ++r)
                p.drawRoundedRect(cellRect(w, r), 1.5, 1.5);
        return;
    }

    // Month labels
    int lastMonth = -1;
    double lastX = -1000;
    for (int w = 0; w < m_weeks.size(); ++w) {
        if (m_weeks[w].isEmpty())
            continue;
        const QDate d = m_weeks[w].first().date;
        if (d.month() == lastMonth)
            continue;
        lastMonth = d.month();
        const double x = kLeft + w * s;
        const QString label = QStringLiteral("%1月").arg(d.month());
        if (x - lastX < s * 3 || x + p.fontMetrics().horizontalAdvance(label) > width())
            continue;
        p.setPen(Theme::Muted);
        p.drawText(QRectF(x, 0, 40, kTop - 2), Qt::AlignLeft | Qt::AlignVCenter, label);
        lastX = x;
    }

    for (int w = 0; w < m_weeks.size(); ++w) {
        for (const auto &d : m_weeks[w]) {
            const int row = d.date.dayOfWeek() % 7;
            const QRectF r = cellRect(w, row);
            const bool hover = (w == m_hoverWeek && row == m_hoverRow);
            p.setPen(hover ? QPen(Theme::Text, 1) : Qt::NoPen);
            p.setBrush(kLevels[level(d.count)]);
            p.drawRoundedRect(r, 1.5, 1.5);
        }
    }
}

void HeatmapWidget::mouseMoveEvent(QMouseEvent *e)
{
    const double s = step();
    const QPointF pos = e->position();
    const int w = int(std::floor((pos.x() - kLeft) / s));
    const int row = int(std::floor((pos.y() - kTop) / s));
    const ContributionDay *d = (row >= 0 && row < 7) ? dayAt(w, row) : nullptr;

    if (!d) {
        if (m_hoverWeek != -1) {
            m_hoverWeek = m_hoverRow = -1;
            update();
        }
        QToolTip::hideText();
        return;
    }
    if (w != m_hoverWeek || row != m_hoverRow) {
        m_hoverWeek = w;
        m_hoverRow = row;
        update();
    }
    const QString date = QLocale(QLocale::Chinese).toString(d->date, "yyyy年M月d日 dddd");
    const QString txt = d->count > 0 ? tr("%1 次贡献 · %2").arg(d->count).arg(date)
                                     : tr("无贡献 · %1").arg(date);
    QToolTip::showText(e->globalPosition().toPoint(), txt, this);
}

void HeatmapWidget::leaveEvent(QEvent *)
{
    m_hoverWeek = m_hoverRow = -1;
    update();
}

// ──────────────────────────── LanguageBar ────────────────────────────

LanguageBar::LanguageBar(QWidget *parent) : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(10);
}

void LanguageBar::setSlices(const QVector<LangSlice> &slices)
{
    m_slices = slices;
    m_total = 0;
    for (const auto &s : m_slices)
        m_total += s.count;
    const int rows = (int(m_slices.size()) + 2) / 3;
    setFixedHeight(8 + (rows ? 8 + rows * 20 : 0));
    update();
}

void LanguageBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const double w = width();

    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, w, 8), 4, 4);
    p.setClipPath(clip);
    p.fillRect(QRectF(0, 0, w, 8), Theme::Card);
    if (m_total > 0) {
        double x = 0;
        for (const auto &s : m_slices) {
            const double sw = w * s.count / m_total;
            p.fillRect(QRectF(x, 0, sw + 0.6, 8), s.color);
            x += sw;
        }
    }
    p.setClipping(false);

    const double colW = w / 3.0;
    const QFont nameFont = pixelFont(font(), 11);
    const QFontMetrics fm(nameFont);
    p.setFont(nameFont);
    for (int i = 0; i < m_slices.size(); ++i) {
        const auto &s = m_slices[i];
        const double x = (i % 3) * colW;
        const double y = 16 + (i / 3) * 20;
        p.setPen(Qt::NoPen);
        p.setBrush(s.color);
        p.drawEllipse(QPointF(x + 5, y + 8), 4, 4);

        const QString pct = QStringLiteral(" %1%").arg(100.0 * s.count / m_total, 0, 'f', 1);
        const int pctW = fm.horizontalAdvance(pct);
        const QString name = fm.elidedText(s.name, Qt::ElideRight, int(colW - 16 - pctW - 4));
        const int nameW = fm.horizontalAdvance(name);
        p.setPen(Theme::Text);
        p.drawText(QRectF(x + 14, y, nameW + 1, 16), Qt::AlignLeft | Qt::AlignVCenter, name);
        p.setPen(Theme::Muted);
        p.drawText(QRectF(x + 14 + nameW, y, pctW + 2, 16), Qt::AlignLeft | Qt::AlignVCenter, pct);
    }
}

// ───────────────────────────── RepoItem ─────────────────────────────

RepoItem::RepoItem(const RepoInfo &repo, bool showActiveTime, QWidget *parent)
    : QWidget(parent), m_repo(repo), m_showActiveTime(showActiveTime)
{
    setFixedHeight(34);
    setCursor(Qt::PointingHandCursor);
    const QDateTime act = repo.activeAt().toLocalTime();
    setToolTip(act.isValid()
                   ? QStringLiteral("%1\n最近活跃：%2").arg(repo.url, act.toString("yyyy-MM-dd HH:mm"))
                   : repo.url);
}

void RepoItem::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_hover) {
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::Hover);
        p.drawRoundedRect(QRectF(rect()), 6, 6);
    }

    const QFont small = pixelFont(font(), 11);
    const QFontMetrics sfm(small);
    const int h = height();

    // Right side: language · ★ stars · (relative time or forks)
    const QString stars = QStringLiteral("★ %1").arg(fmtNum(m_repo.stars));
    const QString tail = m_showActiveTime ? fmtRelativeTime(m_repo.activeAt())
                                          : QStringLiteral("⑂ %1").arg(fmtNum(m_repo.forks));
    const int tailW = sfm.horizontalAdvance(tail);
    const int starsW = sfm.horizontalAdvance(stars);
    const int langW = m_repo.language.isEmpty() ? 0 : sfm.horizontalAdvance(m_repo.language) + 14;

    int x = width() - 8 - tailW;
    p.setFont(small);
    p.setPen(Theme::Muted);
    p.drawText(QRect(x, 0, tailW, h), Qt::AlignVCenter, tail);
    x -= 12 + starsW;
    p.setPen(QColor("#e3b341"));
    p.drawText(QRect(x, 0, starsW, h), Qt::AlignVCenter, stars);
    if (langW) {
        x -= 14 + langW;
        p.setPen(Qt::NoPen);
        p.setBrush(m_repo.languageColor);
        p.drawEllipse(QPointF(x + 4, h / 2.0), 4, 4);
        p.setPen(Theme::Muted);
        p.drawText(QRect(x + 13, 0, langW, h), Qt::AlignVCenter, m_repo.language);
    }
    const int rightEdge = x - 10;

    // Left side: name + badges
    const QFont nameFont = pixelFont(font(), 13, true);
    const QFontMetrics nfm(nameFont);
    QStringList badges;
    if (m_repo.isPrivate)
        badges << tr("私有");
    if (m_repo.isArchived)
        badges << tr("归档");
    int badgesW = 0;
    for (const auto &b : badges)
        badgesW += sfm.horizontalAdvance(b) + 12 + 6;

    const QString name = nfm.elidedText(m_repo.name, Qt::ElideRight, std::max(30, rightEdge - 8 - badgesW));
    const int nameW = nfm.horizontalAdvance(name);
    p.setFont(nameFont);
    p.setPen(Theme::Link);
    p.drawText(QRect(8, 0, nameW + 2, h), Qt::AlignVCenter, name);

    int bx = 8 + nameW + 6;
    p.setFont(pixelFont(font(), 10));
    for (const auto &b : badges) {
        const int bw = sfm.horizontalAdvance(b) + 10;
        const QRectF br(bx, h / 2.0 - 8, bw, 16);
        p.setPen(QPen(Theme::Border, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(br, 8, 8);
        p.setPen(Theme::Muted);
        p.drawText(br, Qt::AlignCenter, b);
        bx += bw + 6;
    }
}

void RepoItem::enterEvent(QEnterEvent *)
{
    m_hover = true;
    update();
}

void RepoItem::leaveEvent(QEvent *)
{
    m_hover = false;
    update();
}

void RepoItem::mousePressEvent(QMouseEvent *e) { e->accept(); }

void RepoItem::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && rect().contains(e->position().toPoint()))
        QDesktopServices::openUrl(QUrl(m_repo.url));
}
