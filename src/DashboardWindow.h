#pragma once

#include "GitHubClient.h"

#include <QTimer>
#include <QWidget>

class QLabel;
class QMenu;
class QAction;
class QToolButton;
class QVBoxLayout;
class QSystemTrayIcon;
class StatCard;
class HeatmapWidget;
class LanguageBar;

class DashboardWindow : public QWidget {
    Q_OBJECT
public:
    explicit DashboardWindow(QWidget *parent = nullptr);
    // Render the widget to a PNG once data has loaded, then quit (for testing).
    void setSnapshotPath(const QString &path) { m_snapshotPath = path; }
    void start();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;
    void moveEvent(QMoveEvent *) override;
    void closeEvent(QCloseEvent *) override;

private:
    void buildUi();
    void buildMenu();
    void buildTray();
    void restorePosition();
    void setStayOnTop(bool on);
    void refresh();
    void promptForToken();
    void fitHeight();
    void setStatus(const QString &text, bool error = false);
    void setRepoSort(bool byRecent);
    void rebuildRepoList();

    void onData(const GitHubData &d);
    void onAvatar(const QPixmap &pm);
    void onError(const QString &msg);

    GitHubClient m_client;
    QTimer m_autoRefresh;
    bool m_hasData = false;
    bool m_sortByRecent = false;
    QVector<RepoInfo> m_repos;
    QString m_profileUrl;
    QString m_snapshotPath;

    QLabel *m_avatar = nullptr;
    QLabel *m_name = nullptr;
    QLabel *m_login = nullptr;
    QLabel *m_bio = nullptr;
    QToolButton *m_refreshBtn = nullptr;
    QToolButton *m_menuBtn = nullptr;
    StatCard *m_cards[6] = {};
    QLabel *m_breakdown = nullptr;
    QLabel *m_heatTotal = nullptr;
    HeatmapWidget *m_heat = nullptr;
    QLabel *m_activity = nullptr;
    LanguageBar *m_lang = nullptr;
    QLabel *m_repoTitle = nullptr;
    QToolButton *m_sortStarBtn = nullptr;
    QToolButton *m_sortRecentBtn = nullptr;
    QVBoxLayout *m_repoBox = nullptr;
    QLabel *m_status = nullptr;

    QMenu *m_menu = nullptr;
    QAction *m_topAction = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
};
