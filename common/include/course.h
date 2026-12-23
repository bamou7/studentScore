#ifndef COURSE_H
#define COURSE_H

#include <QString>

struct Course
{
    QString id;                   // 课程号，唯一，非空，创建后不可修改
    QString name;                 // 课程名，非空
    double credit = 2.0;          // 学分，> 0
    double usualWeight = 20.0;    // 平时成绩权重，单位 %
    double labWeight = 20.0;      // 实验成绩权重，单位 %
    double midtermWeight = 20.0;  // 期中成绩权重，单位 %
    double finalWeight = 40.0;    // 期末成绩权重，单位 %
};

#endif // COURSE_H
