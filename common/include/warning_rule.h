#ifndef WARNING_RULE_H
#define WARNING_RULE_H

struct WarningRule
{
    double passLine = 60.0;    // 单科及格线
    double averageLine = 60.0; // 平均分预警线
    int failCountLine = 2;     // 不及格门数预警线
};

#endif // WARNING_RULE_H
