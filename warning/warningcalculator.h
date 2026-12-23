#ifndef WARNINGCALCULATOR_H
#define WARNINGCALCULATOR_H

#include <QString>
#include <vector>

class DataStore;

// 学业预警等级（规则见 common/rules.md 的 v1 规则）。
enum class WarningLevel
{
    None,
    Yellow,
    Red
};

// 单个学生的预警计算结果；页面只展示 Yellow / Red。
struct WarningRecord
{
    QString studentId;
    QString studentName;
    double average = -1.0; // 学分加权平均分，无成绩时为 -1
    int failedCount = 0;
    WarningLevel level = WarningLevel::None;
    QString reason;
};

// 按当前 WarningRule 计算全部学生的预警结果（包含正常状态，便于页面统计）。
std::vector<WarningRecord> evaluateWarnings(const DataStore &store);

// 等级显示文字：正常 / 黄色预警 / 红色预警。
QString warningLevelText(WarningLevel level);

// 数字显示格式：最多 6 位有效数字，去掉多余的 0。
QString formatWarningNumber(double value);

#endif // WARNINGCALCULATOR_H
