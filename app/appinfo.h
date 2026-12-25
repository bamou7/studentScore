#ifndef APPINFO_H
#define APPINFO_H

#include <QString>

namespace AppInfo {

inline QString version()
{
    return QStringLiteral("2.5.0");
}

inline QString productName()
{
    return QStringLiteral("学生成绩管理与学业预警系统");
}

inline QString authorName()
{
    return QStringLiteral("bamou7");
}

inline QString authorUrl()
{
    return QStringLiteral("https://github.com/bamou7");
}

inline QString repositoryUrl()
{
    return QStringLiteral("https://github.com/bamou7/studentScore");
}

inline QString releasesUrl()
{
    return repositoryUrl() + QStringLiteral("/releases");
}

inline QString latestReleaseApiUrl()
{
    return QStringLiteral("https://api.github.com/repos/bamou7/studentScore/releases/latest");
}

} // namespace AppInfo

#endif // APPINFO_H
