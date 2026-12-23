#ifndef STUDENT_H
#define STUDENT_H

#include <QString>

struct Student
{
    QString id;        // 学号，唯一，非空，创建后不可修改
    QString name;      // 姓名，非空
    QString className; // 班级，非空
    QString major;     // 专业，非空
};

#endif // STUDENT_H
