#include "datastore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>
#include <QSet>
#include <QHash>

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

namespace {

constexpr double kMinScore = 0.0;
constexpr double kMaxScore = 100.0;
constexpr double kWeightTolerance = 0.01;

bool setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

bool isFiniteInRange(double value, double lower, double upper)
{
    return std::isfinite(value) && value >= lower && value <= upper;
}

Student normalized(Student student)
{
    student.id = student.id.trimmed();
    student.name = student.name.trimmed();
    student.className = student.className.trimmed();
    student.major = student.major.trimmed();
    return student;
}

Course normalized(Course course)
{
    course.id = course.id.trimmed();
    course.name = course.name.trimmed();
    return course;
}

ScoreRecord normalized(ScoreRecord score)
{
    score.studentId = score.studentId.trimmed();
    score.courseId = score.courseId.trimmed();
    return score;
}

bool validateStudent(const Student &student, QString *error)
{
    if (student.id.isEmpty()) {
        return setError(error, QStringLiteral("学号不能为空"));
    }
    if (student.name.isEmpty()) {
        return setError(error, QStringLiteral("姓名不能为空"));
    }
    if (student.className.isEmpty()) {
        return setError(error, QStringLiteral("班级不能为空"));
    }
    if (student.major.isEmpty()) {
        return setError(error, QStringLiteral("专业不能为空"));
    }
    return true;
}

bool validateCourse(const Course &course, QString *error)
{
    if (course.id.isEmpty()) {
        return setError(error, QStringLiteral("课程号不能为空"));
    }
    if (course.name.isEmpty()) {
        return setError(error, QStringLiteral("课程名不能为空"));
    }
    if (!std::isfinite(course.credit) || course.credit <= 0.0) {
        return setError(error, QStringLiteral("学分必须大于 0"));
    }

    if (!std::isfinite(course.usualWeight) || course.usualWeight < 0.0) {
        return setError(error, QStringLiteral("平时成绩权重必须为非负数"));
    }
    if (!std::isfinite(course.labWeight) || course.labWeight < 0.0) {
        return setError(error, QStringLiteral("实验成绩权重必须为非负数"));
    }
    if (!std::isfinite(course.midtermWeight) || course.midtermWeight < 0.0) {
        return setError(error, QStringLiteral("期中成绩权重必须为非负数"));
    }
    if (!std::isfinite(course.finalWeight) || course.finalWeight < 0.0) {
        return setError(error, QStringLiteral("期末成绩权重必须为非负数"));
    }

    const double totalWeight = course.usualWeight + course.labWeight
        + course.midtermWeight + course.finalWeight;
    if (std::fabs(totalWeight - 100.0) > kWeightTolerance) {
        return setError(
            error,
            QStringLiteral("课程四项权重之和必须为 100（当前为 %1）")
                .arg(totalWeight, 0, 'f', 2));
    }
    return true;
}

bool validateScore(const ScoreRecord &score, QString *error)
{
    if (!isFiniteInRange(score.usual, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("平时成绩必须在 0–100 之间"));
    }
    if (!isFiniteInRange(score.lab, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("实验成绩必须在 0–100 之间"));
    }
    if (!isFiniteInRange(score.midterm, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("期中成绩必须在 0–100 之间"));
    }
    if (!isFiniteInRange(score.finalExam, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("期末成绩必须在 0–100 之间"));
    }
    return true;
}

bool validateWarningRule(const WarningRule &rule, QString *error)
{
    if (!isFiniteInRange(rule.passLine, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("单科及格线必须在 0–100 之间"));
    }
    if (!isFiniteInRange(rule.averageLine, kMinScore, kMaxScore)) {
        return setError(error, QStringLiteral("平均分预警线必须在 0–100 之间"));
    }
    if (rule.failCountLine < 1) {
        return setError(error, QStringLiteral("不及格门数预警线必须大于等于 1"));
    }
    return true;
}

bool readStringField(const QJsonObject &object,
                     const QString &key,
                     const QString &context,
                     QString *value,
                     QString *error)
{
    const QJsonValue jsonValue = object.value(key);
    if (!jsonValue.isString()) {
        return setError(
            error,
            QStringLiteral("%1.%2 必须为字符串").arg(context, key));
    }
    *value = jsonValue.toString().trimmed();
    return true;
}

bool readNumberField(const QJsonObject &object,
                     const QString &key,
                     const QString &context,
                     double *value,
                     QString *error)
{
    const QJsonValue jsonValue = object.value(key);
    if (!jsonValue.isDouble()) {
        return setError(
            error,
            QStringLiteral("%1.%2 必须为数字").arg(context, key));
    }
    const double number = jsonValue.toDouble();
    if (!std::isfinite(number)) {
        return setError(
            error,
            QStringLiteral("%1.%2 不是有效数字").arg(context, key));
    }
    *value = number;
    return true;
}

bool readArrayField(const QJsonObject &root,
                    const QString &key,
                    QJsonArray *value,
                    QString *error)
{
    if (!root.contains(key)) {
        *value = QJsonArray();
        return true;
    }
    const QJsonValue jsonValue = root.value(key);
    if (!jsonValue.isArray()) {
        return setError(
            error,
            QStringLiteral("%1 必须为数组").arg(key));
    }
    *value = jsonValue.toArray();
    return true;
}

} // namespace

DataStore::DataStore(QObject *parent)
    : QObject(parent)
{
}

const std::vector<Student> &DataStore::students() const
{
    return m_students;
}

const std::vector<Course> &DataStore::courses() const
{
    return m_courses;
}

const std::vector<ScoreRecord> &DataStore::scores() const
{
    return m_scores;
}

bool DataStore::addStudent(const Student &student, QString *error)
{
    if (error) {
        error->clear();
    }

    const Student candidate = normalized(student);
    if (!validateStudent(candidate, error)) {
        return false;
    }
    if (findStudent(candidate.id)) {
        return setError(
            error,
            QStringLiteral("学号已存在：%1").arg(candidate.id));
    }

    m_students.push_back(candidate);
    emit changed();
    return true;
}

bool DataStore::updateStudent(const Student &student, QString *error)
{
    if (error) {
        error->clear();
    }

    const Student candidate = normalized(student);
    if (!validateStudent(candidate, error)) {
        return false;
    }

    auto it = std::find_if(m_students.begin(), m_students.end(),
                           [&candidate](const Student &item) {
                               return item.id == candidate.id;
                           });
    if (it == m_students.end()) {
        return setError(
            error,
            QStringLiteral("未找到学号：%1").arg(candidate.id));
    }

    it->name = candidate.name;
    it->className = candidate.className;
    it->major = candidate.major;
    emit changed();
    return true;
}

bool DataStore::removeStudent(const QString &id, QString *error)
{
    if (error) {
        error->clear();
    }

    const QString key = id.trimmed();
    if (key.isEmpty()) {
        return setError(error, QStringLiteral("学号不能为空"));
    }

    auto it = std::find_if(m_students.begin(), m_students.end(),
                           [&key](const Student &item) {
                               return item.id == key;
                           });
    if (it == m_students.end()) {
        return setError(error, QStringLiteral("未找到学号：%1").arg(key));
    }

    const int scoreCount = static_cast<int>(
        std::count_if(m_scores.cbegin(), m_scores.cend(),
                      [&key](const ScoreRecord &score) {
                          return score.studentId == key;
                      }));
    if (scoreCount > 0) {
        return setError(
            error,
            QStringLiteral("该学生已有 %1 条成绩，不能删除").arg(scoreCount));
    }

    m_students.erase(it);
    emit changed();
    return true;
}

bool DataStore::addCourse(const Course &course, QString *error)
{
    if (error) {
        error->clear();
    }

    const Course candidate = normalized(course);
    if (!validateCourse(candidate, error)) {
        return false;
    }
    if (findCourse(candidate.id)) {
        return setError(
            error,
            QStringLiteral("课程号已存在：%1").arg(candidate.id));
    }

    m_courses.push_back(candidate);
    emit changed();
    return true;
}

bool DataStore::updateCourse(const Course &course, QString *error)
{
    if (error) {
        error->clear();
    }

    const Course candidate = normalized(course);
    if (!validateCourse(candidate, error)) {
        return false;
    }

    auto it = std::find_if(m_courses.begin(), m_courses.end(),
                           [&candidate](const Course &item) {
                               return item.id == candidate.id;
                           });
    if (it == m_courses.end()) {
        return setError(
            error,
            QStringLiteral("未找到课程号：%1").arg(candidate.id));
    }

    it->name = candidate.name;
    it->credit = candidate.credit;
    it->usualWeight = candidate.usualWeight;
    it->labWeight = candidate.labWeight;
    it->midtermWeight = candidate.midtermWeight;
    it->finalWeight = candidate.finalWeight;
    emit changed();
    return true;
}

bool DataStore::removeCourse(const QString &id, QString *error)
{
    if (error) {
        error->clear();
    }

    const QString key = id.trimmed();
    if (key.isEmpty()) {
        return setError(error, QStringLiteral("课程号不能为空"));
    }

    auto it = std::find_if(m_courses.begin(), m_courses.end(),
                           [&key](const Course &item) {
                               return item.id == key;
                           });
    if (it == m_courses.end()) {
        return setError(error, QStringLiteral("未找到课程号：%1").arg(key));
    }

    const int scoreCount = static_cast<int>(
        std::count_if(m_scores.cbegin(), m_scores.cend(),
                      [&key](const ScoreRecord &score) {
                          return score.courseId == key;
                      }));
    if (scoreCount > 0) {
        return setError(
            error,
            QStringLiteral("该课程已有 %1 条成绩，不能删除").arg(scoreCount));
    }

    m_courses.erase(it);
    emit changed();
    return true;
}

bool DataStore::setScore(const ScoreRecord &score, QString *error)
{
    if (error) {
        error->clear();
    }

    const ScoreRecord candidate = normalized(score);
    if (candidate.studentId.isEmpty()) {
        return setError(error, QStringLiteral("学号不能为空"));
    }
    if (!findStudent(candidate.studentId)) {
        return setError(
            error,
            QStringLiteral("未找到学号：%1").arg(candidate.studentId));
    }
    if (candidate.courseId.isEmpty()) {
        return setError(error, QStringLiteral("课程号不能为空"));
    }
    if (!findCourse(candidate.courseId)) {
        return setError(
            error,
            QStringLiteral("未找到课程号：%1").arg(candidate.courseId));
    }
    if (!validateScore(candidate, error)) {
        return false;
    }

    auto it = std::find_if(m_scores.begin(), m_scores.end(),
                           [&candidate](const ScoreRecord &item) {
                               return item.studentId == candidate.studentId
                                   && item.courseId == candidate.courseId;
                           });
    if (it == m_scores.end()) {
        m_scores.push_back(candidate);
    } else {
        it->usual = candidate.usual;
        it->lab = candidate.lab;
        it->midterm = candidate.midterm;
        it->finalExam = candidate.finalExam;
    }

    emit changed();
    return true;
}

bool DataStore::removeScore(const QString &studentId,
                            const QString &courseId,
                            QString *error)
{
    if (error) {
        error->clear();
    }

    const QString studentKey = studentId.trimmed();
    const QString courseKey = courseId.trimmed();
    auto it = std::find_if(m_scores.begin(), m_scores.end(),
                           [&studentKey, &courseKey](const ScoreRecord &item) {
                               return item.studentId == studentKey
                                   && item.courseId == courseKey;
                           });
    if (it == m_scores.end()) {
        return setError(error, QStringLiteral("未找到对应的成绩记录"));
    }

    m_scores.erase(it);
    emit changed();
    return true;
}

bool DataStore::importStudents(const std::vector<Student> &students,
                               int *inserted,
                               int *updated,
                               int *errorIndex,
                               QString *error)
{
    if (error) {
        error->clear();
    }
    if (inserted) {
        *inserted = 0;
    }
    if (updated) {
        *updated = 0;
    }
    if (errorIndex) {
        *errorIndex = -1;
    }
    if (students.empty()) {
        return setError(error, QStringLiteral("没有可导入的学生记录"));
    }

    std::vector<Student> candidates;
    candidates.reserve(students.size());
    QHash<QString, int> firstIndexes;
    for (std::size_t i = 0; i < students.size(); ++i) {
        Student candidate = normalized(students[i]);
        if (!validateStudent(candidate, error)) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return false;
        }
        const auto existing = firstIndexes.constFind(candidate.id);
        if (existing != firstIndexes.cend()) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return setError(
                error,
                QStringLiteral("学号重复：%1（首次出现在第 %2 条记录）")
                    .arg(candidate.id)
                    .arg(existing.value() + 1));
        }
        firstIndexes.insert(candidate.id, static_cast<int>(i));
        candidates.push_back(candidate);
    }

    int insertedCount = 0;
    int updatedCount = 0;
    for (const Student &candidate : candidates) {
        auto it = std::find_if(m_students.begin(), m_students.end(),
                               [&candidate](const Student &item) {
                                   return item.id == candidate.id;
                               });
        if (it == m_students.end()) {
            m_students.push_back(candidate);
            ++insertedCount;
        } else {
            it->name = candidate.name;
            it->className = candidate.className;
            it->major = candidate.major;
            ++updatedCount;
        }
    }
    if (inserted) {
        *inserted = insertedCount;
    }
    if (updated) {
        *updated = updatedCount;
    }
    emit changed();
    return true;
}

bool DataStore::importCourses(const std::vector<Course> &courses,
                              int *inserted,
                              int *updated,
                              int *errorIndex,
                              QString *error)
{
    if (error) {
        error->clear();
    }
    if (inserted) {
        *inserted = 0;
    }
    if (updated) {
        *updated = 0;
    }
    if (errorIndex) {
        *errorIndex = -1;
    }
    if (courses.empty()) {
        return setError(error, QStringLiteral("没有可导入的课程记录"));
    }

    std::vector<Course> candidates;
    candidates.reserve(courses.size());
    QHash<QString, int> firstIndexes;
    for (std::size_t i = 0; i < courses.size(); ++i) {
        Course candidate = normalized(courses[i]);
        if (!validateCourse(candidate, error)) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return false;
        }
        const auto existing = firstIndexes.constFind(candidate.id);
        if (existing != firstIndexes.cend()) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return setError(
                error,
                QStringLiteral("课程号重复：%1（首次出现在第 %2 条记录）")
                    .arg(candidate.id)
                    .arg(existing.value() + 1));
        }
        firstIndexes.insert(candidate.id, static_cast<int>(i));
        candidates.push_back(candidate);
    }

    int insertedCount = 0;
    int updatedCount = 0;
    for (const Course &candidate : candidates) {
        auto it = std::find_if(m_courses.begin(), m_courses.end(),
                               [&candidate](const Course &item) {
                                   return item.id == candidate.id;
                               });
        if (it == m_courses.end()) {
            m_courses.push_back(candidate);
            ++insertedCount;
        } else {
            it->name = candidate.name;
            it->credit = candidate.credit;
            it->usualWeight = candidate.usualWeight;
            it->labWeight = candidate.labWeight;
            it->midtermWeight = candidate.midtermWeight;
            it->finalWeight = candidate.finalWeight;
            ++updatedCount;
        }
    }
    if (inserted) {
        *inserted = insertedCount;
    }
    if (updated) {
        *updated = updatedCount;
    }
    emit changed();
    return true;
}

bool DataStore::importScores(const std::vector<ScoreRecord> &scores,
                             int *inserted,
                             int *updated,
                             int *errorIndex,
                             QString *error)
{
    if (error) {
        error->clear();
    }
    if (inserted) {
        *inserted = 0;
    }
    if (updated) {
        *updated = 0;
    }
    if (errorIndex) {
        *errorIndex = -1;
    }
    if (scores.empty()) {
        return setError(error, QStringLiteral("没有可导入的成绩记录"));
    }

    std::vector<ScoreRecord> candidates;
    candidates.reserve(scores.size());
    QHash<QString, int> firstIndexes;
    for (std::size_t i = 0; i < scores.size(); ++i) {
        ScoreRecord candidate = normalized(scores[i]);
        bool valid = true;
        if (candidate.studentId.isEmpty()) {
            valid = setError(error, QStringLiteral("学号不能为空"));
        } else if (!findStudent(candidate.studentId)) {
            valid = setError(
                error,
                QStringLiteral("未找到学号：%1").arg(candidate.studentId));
        } else if (candidate.courseId.isEmpty()) {
            valid = setError(error, QStringLiteral("课程号不能为空"));
        } else if (!findCourse(candidate.courseId)) {
            valid = setError(
                error,
                QStringLiteral("未找到课程号：%1").arg(candidate.courseId));
        } else if (!validateScore(candidate, error)) {
            valid = false;
        }
        if (!valid) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return false;
        }
        const QString key = candidate.studentId + QChar(0x1f)
            + candidate.courseId;
        const auto existing = firstIndexes.constFind(key);
        if (existing != firstIndexes.cend()) {
            if (errorIndex) {
                *errorIndex = static_cast<int>(i);
            }
            return setError(
                error,
                QStringLiteral("成绩记录重复：学号 %1，课程号 %2"
                               "（首次出现在第 %3 条记录）")
                    .arg(candidate.studentId, candidate.courseId)
                    .arg(existing.value() + 1));
        }
        firstIndexes.insert(key, static_cast<int>(i));
        candidates.push_back(candidate);
    }

    int insertedCount = 0;
    int updatedCount = 0;
    for (const ScoreRecord &candidate : candidates) {
        auto it = std::find_if(
            m_scores.begin(), m_scores.end(),
            [&candidate](const ScoreRecord &item) {
                return item.studentId == candidate.studentId
                    && item.courseId == candidate.courseId;
            });
        if (it == m_scores.end()) {
            m_scores.push_back(candidate);
            ++insertedCount;
        } else {
            it->usual = candidate.usual;
            it->lab = candidate.lab;
            it->midterm = candidate.midterm;
            it->finalExam = candidate.finalExam;
            ++updatedCount;
        }
    }
    if (inserted) {
        *inserted = insertedCount;
    }
    if (updated) {
        *updated = updatedCount;
    }
    emit changed();
    return true;
}

const Student *DataStore::findStudent(const QString &id) const
{
    const QString key = id.trimmed();
    for (const Student &student : m_students) {
        if (student.id == key) {
            return &student;
        }
    }
    return nullptr;
}

const Course *DataStore::findCourse(const QString &id) const
{
    const QString key = id.trimmed();
    for (const Course &course : m_courses) {
        if (course.id == key) {
            return &course;
        }
    }
    return nullptr;
}

const ScoreRecord *DataStore::findScore(const QString &studentId,
                                        const QString &courseId) const
{
    const QString studentKey = studentId.trimmed();
    const QString courseKey = courseId.trimmed();
    for (const ScoreRecord &score : m_scores) {
        if (score.studentId == studentKey && score.courseId == courseKey) {
            return &score;
        }
    }
    return nullptr;
}

double DataStore::totalScore(const ScoreRecord &score) const
{
    const Course *course = findCourse(score.courseId);
    if (!course) {
        return 0.0;
    }

    return score.usual * course->usualWeight / 100.0
        + score.lab * course->labWeight / 100.0
        + score.midterm * course->midtermWeight / 100.0
        + score.finalExam * course->finalWeight / 100.0;
}

double DataStore::studentAverage(const QString &studentId) const
{
    const QString key = studentId.trimmed();
    double weightedTotal = 0.0;
    double totalCredits = 0.0;
    int validCount = 0;

    for (const ScoreRecord &score : m_scores) {
        if (score.studentId != key) {
            continue;
        }
        const Course *course = findCourse(score.courseId);
        if (!course) {
            continue;
        }
        weightedTotal += totalScore(score) * course->credit;
        totalCredits += course->credit;
        ++validCount;
    }

    if (validCount == 0 || totalCredits <= 0.0) {
        return -1.0;
    }
    return weightedTotal / totalCredits;
}

int DataStore::failedCourseCount(const QString &studentId,
                                 double passLine) const
{
    const QString key = studentId.trimmed();
    int count = 0;
    for (const ScoreRecord &score : m_scores) {
        if (score.studentId != key) {
            continue;
        }
        if (!findCourse(score.courseId)) {
            continue;
        }
        if (totalScore(score) < passLine) {
            ++count;
        }
    }
    return count;
}

std::vector<ScoreRecord> DataStore::scoresOfStudent(
    const QString &studentId) const
{
    const QString key = studentId.trimmed();
    std::vector<ScoreRecord> result;
    for (const ScoreRecord &score : m_scores) {
        if (score.studentId == key) {
            result.push_back(score);
        }
    }
    return result;
}

WarningRule DataStore::warningRule() const
{
    return m_warningRule;
}

bool DataStore::setWarningRule(const WarningRule &rule, QString *error)
{
    if (error) {
        error->clear();
    }
    if (!validateWarningRule(rule, error)) {
        return false;
    }

    m_warningRule = rule;
    emit changed();
    return true;
}

bool DataStore::load(const QString &filePath, QString *error)
{
    if (error) {
        error->clear();
    }
    if (filePath.trimmed().isEmpty()) {
        return setError(error, QStringLiteral("数据文件路径不能为空"));
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return setError(
            error,
            QStringLiteral("无法打开数据文件：%1").arg(file.errorString()));
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        return setError(
            error,
            QStringLiteral("读取数据文件失败：%1").arg(file.errorString()));
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return setError(
            error,
            QStringLiteral("JSON 解析失败（位置 %1）：%2")
                .arg(parseError.offset)
                .arg(parseError.errorString()));
    }
    if (!document.isObject()) {
        return setError(error, QStringLiteral("数据文件根节点必须是对象"));
    }
    const QJsonObject root = document.object();

    if (root.contains(QStringLiteral("schemaVersion"))) {
        const QJsonValue version = root.value(QStringLiteral("schemaVersion"));
        if (!version.isDouble() || version.toInt() != 1
            || version.toDouble() != 1.0) {
            return setError(
                error,
                QStringLiteral("不支持的数据文件版本，当前仅支持 schemaVersion=1"));
        }
    }

    QJsonArray studentArray;
    if (!readArrayField(root, QStringLiteral("students"),
                        &studentArray, error)) {
        return false;
    }

    std::vector<Student> parsedStudents;
    QSet<QString> studentIds;
    for (int i = 0; i < studentArray.size(); ++i) {
        const QJsonValue item = studentArray.at(i);
        if (!item.isObject()) {
            return setError(
                error,
                QStringLiteral("students[%1] 必须为对象").arg(i));
        }
        const QJsonObject object = item.toObject();
        const QString context = QStringLiteral("students[%1]").arg(i);

        Student student;
        if (!readStringField(object, QStringLiteral("id"), context,
                             &student.id, error)
            || !readStringField(object, QStringLiteral("name"), context,
                                &student.name, error)
            || !readStringField(object, QStringLiteral("className"), context,
                                &student.className, error)
            || !readStringField(object, QStringLiteral("major"), context,
                                &student.major, error)) {
            return false;
        }
        if (!validateStudent(student, error)) {
            return false;
        }
        if (studentIds.contains(student.id)) {
            return setError(
                error,
                QStringLiteral("学号重复：%1").arg(student.id));
        }
        studentIds.insert(student.id);
        parsedStudents.push_back(student);
    }

    QJsonArray courseArray;
    if (!readArrayField(root, QStringLiteral("courses"),
                        &courseArray, error)) {
        return false;
    }

    std::vector<Course> parsedCourses;
    QSet<QString> courseIds;
    for (int i = 0; i < courseArray.size(); ++i) {
        const QJsonValue item = courseArray.at(i);
        if (!item.isObject()) {
            return setError(
                error,
                QStringLiteral("courses[%1] 必须为对象").arg(i));
        }
        const QJsonObject object = item.toObject();
        const QString context = QStringLiteral("courses[%1]").arg(i);

        Course course;
        if (!readStringField(object, QStringLiteral("id"), context,
                             &course.id, error)
            || !readStringField(object, QStringLiteral("name"), context,
                                &course.name, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("credit"))
            && !readNumberField(object, QStringLiteral("credit"), context,
                                &course.credit, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("usualWeight"))
            && !readNumberField(object, QStringLiteral("usualWeight"), context,
                                &course.usualWeight, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("labWeight"))
            && !readNumberField(object, QStringLiteral("labWeight"), context,
                                &course.labWeight, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("midtermWeight"))
            && !readNumberField(object, QStringLiteral("midtermWeight"), context,
                                &course.midtermWeight, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("finalWeight"))
            && !readNumberField(object, QStringLiteral("finalWeight"), context,
                                &course.finalWeight, error)) {
            return false;
        }
        if (!validateCourse(course, error)) {
            return false;
        }
        if (courseIds.contains(course.id)) {
            return setError(
                error,
                QStringLiteral("课程号重复：%1").arg(course.id));
        }
        courseIds.insert(course.id);
        parsedCourses.push_back(course);
    }

    QJsonArray scoreArray;
    if (!readArrayField(root, QStringLiteral("scores"),
                        &scoreArray, error)) {
        return false;
    }

    std::vector<ScoreRecord> parsedScores;
    std::set<std::pair<QString, QString>> scoreKeys;
    for (int i = 0; i < scoreArray.size(); ++i) {
        const QJsonValue item = scoreArray.at(i);
        if (!item.isObject()) {
            return setError(
                error,
                QStringLiteral("scores[%1] 必须为对象").arg(i));
        }
        const QJsonObject object = item.toObject();
        const QString context = QStringLiteral("scores[%1]").arg(i);

        ScoreRecord score;
        if (!readStringField(object, QStringLiteral("studentId"), context,
                             &score.studentId, error)
            || !readStringField(object, QStringLiteral("courseId"), context,
                                &score.courseId, error)
            || !readNumberField(object, QStringLiteral("usual"), context,
                                &score.usual, error)
            || !readNumberField(object, QStringLiteral("lab"), context,
                                &score.lab, error)
            || !readNumberField(object, QStringLiteral("midterm"), context,
                                &score.midterm, error)
            || !readNumberField(object, QStringLiteral("finalExam"), context,
                                &score.finalExam, error)) {
            return false;
        }
        if (!studentIds.contains(score.studentId)) {
            return setError(
                error,
                QStringLiteral("scores[%1] 引用了不存在的学号：%2")
                    .arg(i)
                    .arg(score.studentId));
        }
        if (!courseIds.contains(score.courseId)) {
            return setError(
                error,
                QStringLiteral("scores[%1] 引用了不存在的课程号：%2")
                    .arg(i)
                    .arg(score.courseId));
        }
        if (!validateScore(score, error)) {
            return false;
        }
        const auto key = std::make_pair(score.studentId, score.courseId);
        if (!scoreKeys.insert(key).second) {
            return setError(
                error,
                QStringLiteral("成绩记录重复：学号 %1，课程号 %2")
                    .arg(score.studentId, score.courseId));
        }
        parsedScores.push_back(score);
    }

    WarningRule parsedRule;
    if (root.contains(QStringLiteral("warningRule"))) {
        const QJsonValue ruleValue = root.value(QStringLiteral("warningRule"));
        if (!ruleValue.isObject()) {
            return setError(error, QStringLiteral("warningRule 必须为对象"));
        }
        const QJsonObject object = ruleValue.toObject();
        const QString context = QStringLiteral("warningRule");

        if (object.contains(QStringLiteral("passLine"))
            && !readNumberField(object, QStringLiteral("passLine"), context,
                                &parsedRule.passLine, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("averageLine"))
            && !readNumberField(object, QStringLiteral("averageLine"), context,
                                &parsedRule.averageLine, error)) {
            return false;
        }
        if (object.contains(QStringLiteral("failCountLine"))) {
            double rawCount = 0.0;
            if (!readNumberField(object, QStringLiteral("failCountLine"),
                                 context, &rawCount, error)) {
                return false;
            }
            if (std::trunc(rawCount) != rawCount
                || rawCount < std::numeric_limits<int>::min()
                || rawCount > std::numeric_limits<int>::max()) {
                return setError(
                    error,
                    QStringLiteral("warningRule.failCountLine 必须为整数"));
            }
            parsedRule.failCountLine = static_cast<int>(rawCount);
        }
    }
    if (!validateWarningRule(parsedRule, error)) {
        return false;
    }

    m_students = std::move(parsedStudents);
    m_courses = std::move(parsedCourses);
    m_scores = std::move(parsedScores);
    m_warningRule = parsedRule;
    if (error) {
        error->clear();
    }
    emit changed();
    return true;
}

bool DataStore::save(const QString &filePath, QString *error) const
{
    if (error) {
        error->clear();
    }
    if (filePath.trimmed().isEmpty()) {
        return setError(error, QStringLiteral("数据文件路径不能为空"));
    }

    const QString directory = QFileInfo(filePath).absolutePath();
    if (!QDir().mkpath(directory)) {
        return setError(
            error,
            QStringLiteral("无法创建数据目录：%1").arg(directory));
    }

    QJsonArray studentArray;
    for (const Student &student : m_students) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), student.id);
        object.insert(QStringLiteral("name"), student.name);
        object.insert(QStringLiteral("className"), student.className);
        object.insert(QStringLiteral("major"), student.major);
        studentArray.append(object);
    }

    QJsonArray courseArray;
    for (const Course &course : m_courses) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), course.id);
        object.insert(QStringLiteral("name"), course.name);
        object.insert(QStringLiteral("credit"), course.credit);
        object.insert(QStringLiteral("usualWeight"), course.usualWeight);
        object.insert(QStringLiteral("labWeight"), course.labWeight);
        object.insert(QStringLiteral("midtermWeight"), course.midtermWeight);
        object.insert(QStringLiteral("finalWeight"), course.finalWeight);
        courseArray.append(object);
    }

    QJsonArray scoreArray;
    for (const ScoreRecord &score : m_scores) {
        QJsonObject object;
        object.insert(QStringLiteral("studentId"), score.studentId);
        object.insert(QStringLiteral("courseId"), score.courseId);
        object.insert(QStringLiteral("usual"), score.usual);
        object.insert(QStringLiteral("lab"), score.lab);
        object.insert(QStringLiteral("midterm"), score.midterm);
        object.insert(QStringLiteral("finalExam"), score.finalExam);
        scoreArray.append(object);
    }

    QJsonObject ruleObject;
    ruleObject.insert(QStringLiteral("passLine"), m_warningRule.passLine);
    ruleObject.insert(QStringLiteral("averageLine"), m_warningRule.averageLine);
    ruleObject.insert(QStringLiteral("failCountLine"), m_warningRule.failCountLine);

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("students"), studentArray);
    root.insert(QStringLiteral("courses"), courseArray);
    root.insert(QStringLiteral("scores"), scoreArray);
    root.insert(QStringLiteral("warningRule"), ruleObject);

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return setError(
            error,
            QStringLiteral("无法写入数据文件：%1").arg(file.errorString()));
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return setError(
            error,
            QStringLiteral("写入数据文件失败：%1").arg(file.errorString()));
    }
    if (!file.commit()) {
        return setError(
            error,
            QStringLiteral("保存数据文件失败：%1").arg(file.errorString()));
    }

    if (error) {
        error->clear();
    }
    return true;
}
