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
