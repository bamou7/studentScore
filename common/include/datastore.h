#ifndef DATASTORE_H
#define DATASTORE_H

#include "course.h"
#include "score_record.h"
#include "student.h"
#include "warning_rule.h"

#include <QObject>
#include <QString>
#include <vector>

class DataStore : public QObject
{
    Q_OBJECT

public:
    explicit DataStore(QObject *parent = nullptr);

    const std::vector<Student> &students() const;
    const std::vector<Course> &courses() const;
    const std::vector<ScoreRecord> &scores() const;

    bool addStudent(const Student &student, QString *error = nullptr);
    bool updateStudent(const Student &student, QString *error = nullptr);
    bool removeStudent(const QString &id, QString *error = nullptr);

    bool addCourse(const Course &course, QString *error = nullptr);
    bool updateCourse(const Course &course, QString *error = nullptr);
    bool removeCourse(const QString &id, QString *error = nullptr);

    bool setScore(const ScoreRecord &score, QString *error = nullptr);
    bool removeScore(const QString &studentId,
                     const QString &courseId,
                     QString *error = nullptr);

    // v2.4 Excel 导入：按主键存在则更新、不存在则新增，整批成功或整批不改。
    // errorIndex 为失败记录在输入 vector 中的 0 基下标（非行号），成功或
    // 整批级错误时为 -1；inserted/updated 仅在成功时写入。
    bool importStudents(const std::vector<Student> &students,
                        int *inserted = nullptr,
                        int *updated = nullptr,
                        int *errorIndex = nullptr,
                        QString *error = nullptr);
    bool importCourses(const std::vector<Course> &courses,
                       int *inserted = nullptr,
                       int *updated = nullptr,
                       int *errorIndex = nullptr,
                       QString *error = nullptr);
    bool importScores(const std::vector<ScoreRecord> &scores,
                      int *inserted = nullptr,
                      int *updated = nullptr,
                      int *errorIndex = nullptr,
                      QString *error = nullptr);

    const Student *findStudent(const QString &id) const;
    const Course *findCourse(const QString &id) const;
    const ScoreRecord *findScore(const QString &studentId,
                                 const QString &courseId) const;

    double totalScore(const ScoreRecord &score) const;
    double studentAverage(const QString &studentId) const;
    int failedCourseCount(const QString &studentId, double passLine) const;
    std::vector<ScoreRecord> scoresOfStudent(const QString &studentId) const;

    WarningRule warningRule() const;
    bool setWarningRule(const WarningRule &rule, QString *error = nullptr);

    bool load(const QString &filePath, QString *error = nullptr);
    bool save(const QString &filePath, QString *error = nullptr) const;

signals:
    void changed();

private:
    std::vector<Student> m_students;
    std::vector<Course> m_courses;
    std::vector<ScoreRecord> m_scores;
    WarningRule m_warningRule;
};

#endif // DATASTORE_H
