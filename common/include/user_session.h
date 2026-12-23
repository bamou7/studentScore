#ifndef USER_SESSION_H
#define USER_SESSION_H

#include <QString>

// 当前进入系统的身份。启动时由角色选择产生；以后可改为登录成功后产生。
enum class UserRole
{
    Student,
    Teacher,
    Counselor,
    Admin
};

struct UserSession
{
    UserRole role = UserRole::Student;
    QString userId;             // 学生填学号；老师/辅导员/管理员暂时留空，登录后填
    QString displayName;        // 显示名称
    bool authenticated = false; // 当前角色选择为 false；以后登录成功设 true
};

#endif // USER_SESSION_H
