#include "updatechecker.h"

#include "appinfo.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

#include <utility>

UpdateChecker::UpdateChecker(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
}

bool UpdateChecker::isBusy() const
{
    return !m_reply.isNull();
}

void UpdateChecker::checkLatest(Callback callback)
{
    UpdateCheckResult immediate;
    immediate.currentVersion = normalizedVersion(AppInfo::version());
    if (m_reply) {
        immediate.error = QStringLiteral("正在检查更新，请稍候。");
        if (callback) {
            callback(immediate);
        }
        return;
    }

    QNetworkRequest request(QUrl(AppInfo::latestReleaseApiUrl()));
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("studentScore/%1").arg(AppInfo::version()));
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(15000);

    QNetworkReply *reply = m_network->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, callback = std::move(callback)]() {
        m_reply = nullptr;
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError replyError = reply->error();
        const QString replyErrorText = reply->errorString();
        const int status = reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
        reply->deleteLater();

        if (replyError != QNetworkReply::NoError) {
            UpdateCheckResult result;
            result.currentVersion = normalizedVersion(AppInfo::version());
            if (status == 403 || status == 429) {
                result.error = QStringLiteral(
                    "GitHub API 暂时限制了请求次数（HTTP %1）。\n"
                    "请稍后再试，或打开项目发布页面手动查看更新。")
                    .arg(status);
            } else if (status > 0) {
                result.error = QStringLiteral(
                    "检查更新失败（HTTP %1）：%2\n"
                    "可以打开项目发布页面手动查看更新。")
                    .arg(status)
                    .arg(replyErrorText);
            } else {
                result.error = QStringLiteral(
                    "暂时无法连接 GitHub 检查更新：%1\n"
                    "请检查网络后重试，或打开项目发布页面手动查看。")
                    .arg(replyErrorText);
            }
            if (callback) {
                callback(result);
            }
            return;
        }
        if (status != 0 && status != 200) {
            UpdateCheckResult result;
            result.currentVersion = normalizedVersion(AppInfo::version());
            result.error = QStringLiteral(
                "检查更新失败（GitHub 返回 HTTP %1）。\n"
                "请稍后再试，或打开项目发布页面手动查看。")
                .arg(status);
            if (callback) {
                callback(result);
            }
            return;
        }

        const UpdateCheckResult result =
            parseLatestRelease(data, AppInfo::version());
        if (callback) {
            callback(result);
        }
    });
}

QString UpdateChecker::normalizedVersion(const QString &text)
{
    QString value = text.trimmed();
    if (value.startsWith(QLatin1Char('v'))
        || value.startsWith(QLatin1Char('V'))) {
        value.remove(0, 1);
    }
    static const QRegularExpression versionPattern(
        QStringLiteral("^([0-9]+)(?:\\.([0-9]+))?(?:\\.([0-9]+))?"));
    const QRegularExpressionMatch match = versionPattern.match(value);
    if (!match.hasMatch()) {
        return QString();
    }
    const int major = match.captured(1).toInt();
    const int minor = match.captured(2).isEmpty()
        ? 0
        : match.captured(2).toInt();
    const int patch = match.captured(3).isEmpty()
        ? 0
        : match.captured(3).toInt();
    return QStringLiteral("%1.%2.%3").arg(major).arg(minor).arg(patch);
}

bool UpdateChecker::isNewerVersion(const QString &candidate,
                                   const QString &current)
{
    const QString normalizedCandidate = normalizedVersion(candidate);
    const QString normalizedCurrent = normalizedVersion(current);
    if (normalizedCandidate.isEmpty() || normalizedCurrent.isEmpty()) {
        return false;
    }
    const QStringList candidateParts =
        normalizedCandidate.split(QLatin1Char('.'));
    const QStringList currentParts =
        normalizedCurrent.split(QLatin1Char('.'));
    for (int index = 0; index < 3; ++index) {
        const int left = candidateParts.value(index).toInt();
        const int right = currentParts.value(index).toInt();
        if (left != right) {
            return left > right;
        }
    }
    return false;
}

UpdateCheckResult UpdateChecker::parseLatestRelease(
    const QByteArray &json,
    const QString &currentVersion)
{
    UpdateCheckResult result;
    result.currentVersion = normalizedVersion(currentVersion);

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        result.error = QStringLiteral(
            "GitHub 返回了无法解析的版本信息，请稍后再试。");
        return result;
    }
    const QJsonObject object = document.object();
    result.latestTag = object.value(QStringLiteral("tag_name")).toString().trimmed();
    result.latestVersion = normalizedVersion(result.latestTag);
    if (result.latestVersion.isEmpty()) {
        result.error = QStringLiteral(
            "GitHub 发布信息中没有有效的版本号，无法比较版本。");
        return result;
    }

    result.releaseTitle = object.value(QStringLiteral("name")).toString().trimmed();
    if (result.releaseTitle.isEmpty()) {
        result.releaseTitle = result.latestTag;
    }
    result.releaseNotes = object.value(QStringLiteral("body")).toString();
    result.releasePageUrl = object.value(QStringLiteral("html_url")).toString().trimmed();
    if (result.releasePageUrl.isEmpty()) {
        result.releasePageUrl = AppInfo::releasesUrl();
    }
    result.publishedAt =
        object.value(QStringLiteral("published_at")).toString();

    // 选择 Windows 安装包资源；没有匹配资源时仍可打开发布页面手动下载。
    const QJsonArray assets = object.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &value : assets) {
        const QJsonObject asset = value.toObject();
        const QString name = asset.value(QStringLiteral("name")).toString();
        const QString url =
            asset.value(QStringLiteral("browser_download_url")).toString();
        if (url.isEmpty()) {
            continue;
        }
        const bool isSetup =
            name.endsWith(QStringLiteral("_Setup.exe"), Qt::CaseInsensitive)
            || name.compare(QStringLiteral("Setup.exe"), Qt::CaseInsensitive) == 0;
        if (!isSetup) {
            continue;
        }
        result.downloadName = name;
        result.downloadUrl = url;
        result.downloadSize =
            static_cast<qint64>(asset.value(QStringLiteral("size")).toDouble());
        if (name.contains(result.latestVersion)
            || name.contains(result.latestTag)) {
            break;
        }
    }

    result.updateAvailable =
        isNewerVersion(result.latestVersion, result.currentVersion);
    result.ok = true;
    return result;
}
