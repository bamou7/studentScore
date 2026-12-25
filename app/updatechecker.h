#ifndef UPDATECHECKER_H
#define UPDATECHECKER_H

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

struct UpdateCheckResult
{
    bool ok = false;
    bool updateAvailable = false;
    QString error;
    QString currentVersion;
    QString latestVersion;
    QString latestTag;
    QString releaseTitle;
    QString releaseNotes;
    QString releasePageUrl;
    QString downloadUrl;
    QString downloadName;
    qint64 downloadSize = 0;
    QString publishedAt;
};

// 使用 GitHub Releases 最新正式版接口检查更新。不自动下载或运行安装包，
// 有新版本时由帮助菜单提示并打开发布页面。
class UpdateChecker : public QObject
{
public:
    using Callback = std::function<void(const UpdateCheckResult &)>;

    explicit UpdateChecker(QObject *parent = nullptr);

    bool isBusy() const;
    void checkLatest(Callback callback);

    static UpdateCheckResult parseLatestRelease(
        const QByteArray &json,
        const QString &currentVersion = QStringLiteral("2.5.0"));
    static QString normalizedVersion(const QString &text);
    static bool isNewerVersion(const QString &candidate,
                               const QString &current);

private:
    QNetworkAccessManager *m_network = nullptr;
    QPointer<QNetworkReply> m_reply;
};

#endif // UPDATECHECKER_H
