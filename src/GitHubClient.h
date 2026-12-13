#pragma once

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPixmap>
#include <QVector>
#include <functional>

struct RepoInfo {
    QString name;
    QString url;
    QString language;
    QColor languageColor;
    int stars = 0;
    int forks = 0;
    bool isPrivate = false;
    bool isFork = false;
    bool isArchived = false;
    QDateTime updatedAt;
    QDateTime pushedAt;

    QDateTime activeAt() const { return pushedAt.isValid() ? pushedAt : updatedAt; }
};

struct ContributionDay {
    QDate date;
    int count = 0;
};

struct GitHubData {
    QString login, name, bio, avatarUrl, htmlUrl;
    int followers = 0, following = 0;

    int totalRepos = 0, publicRepos = 0, privateRepos = 0, forkRepos = 0, archivedRepos = 0;
    int totalStars = 0, totalForks = 0;

    int totalContributions = 0;
    int commits = 0, pullRequests = 0, issues = 0, reviews = 0;
    int currentStreak = 0, longestStreak = 0;
    ContributionDay bestDay;
    QVector<QVector<ContributionDay>> weeks;

    QVector<RepoInfo> repos;  // sorted by stars desc
};

class GitHubClient : public QObject {
    Q_OBJECT
public:
    explicit GitHubClient(QObject *parent = nullptr);

    void setToken(const QString &token) { m_token = token; }
    bool hasToken() const { return !m_token.isEmpty(); }
    bool isBusy() const { return m_busy; }
    void refresh();

    // GITHUB_TOKEN / GH_TOKEN env -> saved setting -> `gh auth token`
    static QString discoverToken();

signals:
    void dataReady(const GitHubData &data);
    void avatarReady(const QPixmap &avatar);
    void failed(const QString &message);

private:
    using Handler = std::function<void(const QJsonObject &)>;
    void post(const QString &query, const QJsonObject &variables, Handler onData);
    void appendRepos(const QJsonObject &repoConnection);
    void continueOrFinish(const QJsonObject &repoConnection);
    void finish();
    void fail(const QString &message);
    void fetchAvatar(const QString &url);

    QNetworkAccessManager m_nam;
    QString m_token;
    QString m_lastAvatarUrl;
    GitHubData m_pending;
    bool m_busy = false;
};
