#ifndef PERMISSIONS_H
#define PERMISSIONS_H

#include "user_session.h"

// 权限判断集中在这个头文件里；页面和控件只调用这里的能力函数，
// 不要在各页面里自行比较 UserRole。
namespace Permissions {

enum class Page
{
    Students,
    Courses,
    Scores,
    Query,
    Warning
};

// 当前能进入哪些页面。
inline bool canViewPage(const UserSession &session, Page page)
{
    if (session.role == UserRole::Student) {
        return page == Page::Query || page == Page::Warning;
    }
    return true;
}

// 各页面是否允许修改数据。即使页面可见，也只允许对应能力。
inline bool canEditStudents(const UserSession &session)
{
    return session.role == UserRole::Counselor
        || session.role == UserRole::Admin;
}

inline bool canEditCourses(const UserSession &session)
{
    return session.role == UserRole::Teacher
        || session.role == UserRole::Counselor
        || session.role == UserRole::Admin;
}

inline bool canEditScores(const UserSession &session)
{
    return session.role == UserRole::Teacher
        || session.role == UserRole::Admin;
}

inline bool canEditWarningRules(const UserSession &session)
{
    return session.role == UserRole::Counselor
        || session.role == UserRole::Admin;
}

// 学生只能查看本人数据；老师、辅导员、管理员当前演示版可查看全部数据。
inline bool isOwnDataOnly(const UserSession &session)
{
    return session.role == UserRole::Student;
}

inline bool canViewAllData(const UserSession &session)
{
    return !isOwnDataOnly(session);
}

// 学生的视角是只读的，不显示数据文件的保存/重载入口。
inline bool canSaveData(const UserSession &session)
{
    return !isOwnDataOnly(session);
}

inline QString roleName(UserRole role)
{
    switch (role) {
    case UserRole::Student:
        return QStringLiteral("学生");
    case UserRole::Teacher:
        return QStringLiteral("老师");
    case UserRole::Counselor:
        return QStringLiteral("辅导员");
    case UserRole::Admin:
        return QStringLiteral("管理员");
    }
    return QStringLiteral("未知身份");
}

inline QString sessionDisplayText(const UserSession &session)
{
    QString text = roleName(session.role);
    if (!session.displayName.isEmpty() && session.displayName != text) {
        text += QStringLiteral(" ") + session.displayName;
    }
    if (!session.userId.isEmpty()) {
        text += QStringLiteral("（%1）").arg(session.userId);
    }
    if (!session.authenticated) {
        text += QStringLiteral(" · 演示身份");
    }
    return text;
}

} // namespace Permissions

#endif // PERMISSIONS_H
