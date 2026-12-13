#include "GitHubClient.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QUrlQuery>
#include <algorithm>

namespace {

const char *kRepoFields = R"(
    totalCount
    pageInfo { hasNextPage endCursor }
    nodes {
      name url stargazerCount forkCount isPrivate isFork isArchived updatedAt pushedAt
      primaryLanguage { name color }
    })";

QString firstQuery()
{
    return QStringLiteral(R"(
query($cursor: String) {
  viewer {
    login name bio avatarUrl url
    followers { totalCount }
    following { totalCount }
    contributionsCollection {
      totalCommitContributions
      totalPullRequestContributions
      totalIssueContributions
      totalPullRequestReviewContributions
      contributionCalendar {
        totalContributions
        weeks { contributionDays { date contributionCount } }
      }
    }
    repositories(first: 100, after: $cursor, ownerAffiliations: OWNER,
                 orderBy: {field: STARGAZERS, direction: DESC}) {%1
    }
  }
})").arg(QString::fromLatin1(kRepoFields));
}

QString repoPageQuery()
{
    return QStringLiteral(R"(
query($cursor: String) {
  viewer {
    repositories(first: 100, after: $cursor, ownerAffiliations: OWNER,
                 orderBy: {field: STARGAZERS, direction: DESC}) {%1
    }
  }
})").arg(QString::fromLatin1(kRepoFields));
}

} // namespace

GitHubClient::GitHubClient(QObject *parent) : QObject(parent) {}

QString GitHubClient::discoverToken()
{
    const auto env = QProcessEnvironment::systemEnvironment();
    for (const char *key : {"GITHUB_TOKEN", "GH_TOKEN"}) {
        const QString v = env.value(QString::fromLatin1(key)).trimmed();
        if (!v.isEmpty())
            return v;
    }

    const QString saved = QSettings().value("auth/token").toString().trimmed();
    if (!saved.isEmpty())
        return saved;

    // GUI apps on macOS don't inherit the shell PATH, so probe common locations.
    const QStringList candidates = {"/opt/homebrew/bin/gh", "/usr/local/bin/gh", "/usr/bin/gh", "gh"};
    for (const QString &gh : candidates) {
        if (gh.startsWith('/') && !QFileInfo::exists(gh))
            continue;
        QProcess p;
        p.start(gh, {"auth", "token"});
        if (!p.waitForFinished(5000)) {
            p.kill();
            continue;
        }
        if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
            const QString t = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            if (!t.isEmpty())
                return t;
        }
    }
    return {};
}

void GitHubClient::refresh()
{
    if (m_busy)
        return;
    if (m_token.isEmpty()) {
        emit failed(tr("未找到 GitHub Token，请右键 → 设置 Token"));
        return;
    }
    m_busy = true;
    m_pending = GitHubData{};

    post(firstQuery(), QJsonObject{}, [this](const QJsonObject &data) {
        const QJsonObject v = data["viewer"].toObject();
        m_pending.login = v["login"].toString();
        m_pending.name = v["name"].toString();
        m_pending.bio = v["bio"].toString();
        m_pending.avatarUrl = v["avatarUrl"].toString();
        m_pending.htmlUrl = v["url"].toString();
        m_pending.followers = v["followers"].toObject()["totalCount"].toInt();
        m_pending.following = v["following"].toObject()["totalCount"].toInt();

        const QJsonObject cc = v["contributionsCollection"].toObject();
        m_pending.commits = cc["totalCommitContributions"].toInt();
        m_pending.pullRequests = cc["totalPullRequestContributions"].toInt();
        m_pending.issues = cc["totalIssueContributions"].toInt();
        m_pending.reviews = cc["totalPullRequestReviewContributions"].toInt();

        const QJsonObject cal = cc["contributionCalendar"].toObject();
        m_pending.totalContributions = cal["totalContributions"].toInt();
        for (const QJsonValue &wv : cal["weeks"].toArray()) {
            QVector<ContributionDay> week;
            for (const QJsonValue &dv : wv.toObject()["contributionDays"].toArray()) {
                const QJsonObject d = dv.toObject();
                week.append({QDate::fromString(d["date"].toString(), Qt::ISODate),
                             d["contributionCount"].toInt()});
            }
            m_pending.weeks.append(week);
        }

        fetchAvatar(m_pending.avatarUrl);

        const QJsonObject repos = v["repositories"].toObject();
        m_pending.totalRepos = repos["totalCount"].toInt();
        appendRepos(repos);
        continueOrFinish(repos);
    });
}

void GitHubClient::post(const QString &query, const QJsonObject &variables, Handler onData)
{
    QNetworkRequest req(QUrl("https://api.github.com/graphql"));
    req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    req.setRawHeader("User-Agent", "GitHubWidget-Qt");
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    req.setTransferTimeout(20000);

    const QJsonObject body{{"query", query}, {"variables", variables}};
    QNetworkReply *reply = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));

    connect(reply, &QNetworkReply::finished, this, [this, reply, onData] {
        reply->deleteLater();
        const QByteArray raw = reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (status == 401) {
            fail(tr("Token 无效或已过期 (401)"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError && raw.isEmpty()) {
            fail(tr("网络错误：%1").arg(reply->errorString()));
            return;
        }
        QJsonParseError pe{};
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &pe);
        if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
            fail(tr("响应解析失败 (HTTP %1)").arg(status));
            return;
        }
        const QJsonObject root = doc.object();
        const QJsonObject data = root["data"].toObject();
        if (data["viewer"].isNull() || data.isEmpty()) {
            const QJsonArray errs = root["errors"].toArray();
            const QString msg = errs.isEmpty() ? root["message"].toString(tr("未知错误"))
                                               : errs.first().toObject()["message"].toString();
            fail(tr("GitHub API 错误：%1").arg(msg));
            return;
        }
        onData(data);
    });
}

void GitHubClient::appendRepos(const QJsonObject &conn)
{
    for (const QJsonValue &nv : conn["nodes"].toArray()) {
        const QJsonObject n = nv.toObject();
        RepoInfo r;
        r.name = n["name"].toString();
        r.url = n["url"].toString();
        r.stars = n["stargazerCount"].toInt();
        r.forks = n["forkCount"].toInt();
        r.isPrivate = n["isPrivate"].toBool();
        r.isFork = n["isFork"].toBool();
        r.isArchived = n["isArchived"].toBool();
        r.updatedAt = QDateTime::fromString(n["updatedAt"].toString(), Qt::ISODate);
        r.pushedAt = QDateTime::fromString(n["pushedAt"].toString(), Qt::ISODate);
        const QJsonObject lang = n["primaryLanguage"].toObject();
        r.language = lang["name"].toString();
        r.languageColor = QColor(lang["color"].toString("#8b949e"));
        m_pending.repos.append(r);
    }
}

void GitHubClient::continueOrFinish(const QJsonObject &conn)
{
    const QJsonObject pi = conn["pageInfo"].toObject();
    if (!pi["hasNextPage"].toBool()) {
        finish();
        return;
    }
    const QJsonObject vars{{"cursor", pi["endCursor"].toString()}};
    post(repoPageQuery(), vars, [this](const QJsonObject &data) {
        const QJsonObject repos = data["viewer"].toObject()["repositories"].toObject();
        appendRepos(repos);
        continueOrFinish(repos);
    });
}

void GitHubClient::finish()
{
    GitHubData &d = m_pending;

    for (const RepoInfo &r : d.repos) {
        d.totalStars += r.stars;
        d.totalForks += r.forks;
        (r.isPrivate ? d.privateRepos : d.publicRepos)++;
        if (r.isFork)
            d.forkRepos++;
        if (r.isArchived)
            d.archivedRepos++;
    }
    std::stable_sort(d.repos.begin(), d.repos.end(), [](const RepoInfo &a, const RepoInfo &b) {
        if (a.stars != b.stars)
            return a.stars > b.stars;
        return a.updatedAt > b.updatedAt;
    });

    // Streaks and best day
    QVector<ContributionDay> days;
    for (const auto &w : d.weeks)
        days += w;
    int run = 0;
    for (const auto &day : days) {
        run = day.count > 0 ? run + 1 : 0;
        d.longestStreak = std::max(d.longestStreak, run);
        if (day.count > d.bestDay.count)
            d.bestDay = day;
    }
    int i = int(days.size()) - 1;
    if (i >= 0 && days[i].count == 0)
        --i;  // today without contributions yet doesn't break the streak
    for (; i >= 0 && days[i].count > 0; --i)
        d.currentStreak++;

    m_busy = false;
    emit dataReady(d);
}

void GitHubClient::fail(const QString &message)
{
    m_busy = false;
    emit failed(message);
}

void GitHubClient::fetchAvatar(const QString &url)
{
    if (url.isEmpty() || url == m_lastAvatarUrl)
        return;
    QUrl u(url);
    QUrlQuery q(u);
    q.removeQueryItem("s");
    q.addQueryItem("s", "160");
    u.setQuery(q);

    QNetworkRequest req(u);
    req.setRawHeader("User-Agent", "GitHubWidget-Qt");
    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url] {
        reply->deleteLater();
        QPixmap pm;
        const QByteArray bytes = reply->readAll();
        if (reply->error() == QNetworkReply::NoError && pm.loadFromData(bytes)) {
            m_lastAvatarUrl = url;
            emit avatarReady(pm);
        }
    });
}
