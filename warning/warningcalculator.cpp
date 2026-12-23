#include "warningcalculator.h"

#include "datastore.h"

#include <QStringList>

#include <cmath>

QString formatWarningNumber(double value)
{
    if (!std::isfinite(value)) {
        return QStringLiteral("—");
    }
    QString text = QString::number(value, 'g', 6);
    if (text == QLatin1String("-0")) {
        text = QStringLiteral("0");
    }
    return text;
}

namespace {

QString failedCourseDetail(const DataStore &store,
                           const QString &studentId,
                           double passLine)
{
    QStringList failedCourses;
    for (const ScoreRecord &score : store.scoresOfStudent(studentId)) {
        const Course *course = store.findCourse(score.courseId);
        if (!course) {
            continue;
        }
        const double total = store.totalScore(score);
        if (total < passLine) {
            failedCourses << QStringLiteral("%1(%2)")
                                 .arg(course->name, formatWarningNumber(total));
        }
    }
    if (failedCourses.isEmpty()) {
        // 正常情况下不会发生；避免出现“不及格 N 门：”这样的空明细。
        return QStringLiteral("课程信息缺失");
    }
    return failedCourses.join(QStringLiteral("、"));
}

QString buildReason(const DataStore &store,
                    const WarningRecord &record,
                    const WarningRule &rule,
                    bool hasScores)
{
    QStringList parts;

    if (record.failedCount > 0) {
        const QString detail = failedCourseDetail(store, record.studentId,
                                                  rule.passLine);
        if (record.failedCount >= rule.failCountLine) {
            parts << QStringLiteral("不及格 %1 门（达到预警线 %2 门）：%3")
                         .arg(record.failedCount)
                         .arg(rule.failCountLine)
                         .arg(detail);
        } else {
            parts << QStringLiteral("不及格 %1 门：%2")
                         .arg(record.failedCount)
                         .arg(detail);
        }
    } else {
        parts << QStringLiteral("无不及格课程");
    }

    if (hasScores) {
        if (record.average < rule.averageLine) {
            parts << QStringLiteral("加权平均 %1（低于预警线 %2）")
                         .arg(formatWarningNumber(record.average),
                              formatWarningNumber(rule.averageLine));
        } else {
            parts << QStringLiteral("加权平均 %1")
                         .arg(formatWarningNumber(record.average));
        }
    } else {
        parts << QStringLiteral("暂无成绩");
    }

    return parts.join(QStringLiteral("；"));
}

} // namespace

std::vector<WarningRecord> evaluateWarnings(const DataStore &store)
{
    const WarningRule rule = store.warningRule();
    std::vector<WarningRecord> records;
    records.reserve(store.students().size());

    for (const Student &student : store.students()) {
        WarningRecord record;
        record.studentId = student.id;
        record.studentName = student.name;
        record.average = store.studentAverage(student.id);
        record.failedCount = store.failedCourseCount(student.id, rule.passLine);

        // 无成绩（平均分为 -1）的学生不参与平均分预警，避免误判。
        const bool hasScores = record.average >= 0.0;
        const bool failCountReached = record.failedCount >= rule.failCountLine;
        const bool averageBelowLine = hasScores
            && record.average < rule.averageLine;

        if (failCountReached || averageBelowLine) {
            record.level = WarningLevel::Red;
        } else if (record.failedCount >= 1) {
            record.level = WarningLevel::Yellow;
        } else {
            record.level = WarningLevel::None;
        }

        if (record.level != WarningLevel::None) {
            record.reason = buildReason(store, record, rule, hasScores);
        }
        records.push_back(record);
    }

    return records;
}

QString warningLevelText(WarningLevel level)
{
    switch (level) {
    case WarningLevel::Red:
        return QStringLiteral("红色预警");
    case WarningLevel::Yellow:
        return QStringLiteral("黄色预警");
    case WarningLevel::None:
        return QStringLiteral("正常");
    }
    return QStringLiteral("正常");
}
