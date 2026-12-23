#ifndef SCORE_RECORD_H
#define SCORE_RECORD_H

#include <QString>

struct ScoreRecord
{
    QString studentId;
    QString courseId;
    double usual = 0.0;      // 平时分
    double lab = 0.0;        // 实验分
    double midterm = 0.0;    // 期中分
    double finalExam = 0.0;  // 期末分
};

#endif // SCORE_RECORD_H
