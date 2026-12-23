#include <QtTest>

#include "datastore.h"
#include "querypage.h"
#include "user_session.h"

#include <xlsxcell.h>
#include <xlsxcellrange.h>
#include <xlsxdocument.h>
#include <xlsxformat.h>
#include <xlsxzipreader_p.h>

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QStringList>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

namespace {

constexpr int kTimeoutMs = 5000;

bool addStudent(DataStore &store, const QString &id, const QString &name)
{
    Student student;
    student.id = id;
    student.name = name;
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    return store.addStudent(student);
}

bool addCourse(DataStore &store, const QString &id, const QString &name, double credit)
{
    Course course;
    course.id = id;
    course.name = name;
    course.credit = credit;
    course.usualWeight = 0.0;
    course.labWeight = 0.0;
    course.midtermWeight = 0.0;
    course.finalWeight = 100.0;
    return store.addCourse(course);
}

// 课程期末权重 100%，因此 totalScore() 恰好等于 total。
bool addTotal(DataStore &store, const QString &studentId,
              const QString &courseId, double total)
{
    ScoreRecord score;
    score.studentId = studentId;
    score.courseId = courseId;
    score.usual = 0.0;
    score.lab = 0.0;
    score.midterm = 0.0;
    score.finalExam = total;
    return store.setScore(score);
}

UserSession makeSession(UserRole role,
                        const QString &userId = QString(),
                        const QString &displayName = QString())
{
    UserSession session;
    session.role = role;
    session.userId = userId;
    session.displayName = displayName;
    return session;
}

UserSession adminSession()
{
    return makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));
}

// 8 条成绩：
// 优秀 2、良好 2、中等 2、及格 1、不及格 1。
// 课程 CA 学分 2，课程 CB 学分 3；S5 没有成绩。
bool buildDistributionStore(DataStore &store)
{
    return addStudent(store, QStringLiteral("S1"), QStringLiteral("张三"))
        && addStudent(store, QStringLiteral("S2"), QStringLiteral("李四"))
        && addStudent(store, QStringLiteral("S3"), QStringLiteral("王五"))
        && addStudent(store, QStringLiteral("S4"), QStringLiteral("赵六"))
        && addStudent(store, QStringLiteral("S5"), QStringLiteral("钱七"))
        && addCourse(store, QStringLiteral("CA"), QStringLiteral("高等数学"), 2.0)
        && addCourse(store, QStringLiteral("CB"), QStringLiteral("大学英语"), 3.0)
        && addTotal(store, QStringLiteral("S1"), QStringLiteral("CA"), 95.0)
        && addTotal(store, QStringLiteral("S1"), QStringLiteral("CB"), 85.0)
        && addTotal(store, QStringLiteral("S2"), QStringLiteral("CA"), 90.0)
        && addTotal(store, QStringLiteral("S2"), QStringLiteral("CB"), 75.0)
        && addTotal(store, QStringLiteral("S3"), QStringLiteral("CA"), 80.0)
        && addTotal(store, QStringLiteral("S3"), QStringLiteral("CB"), 60.0)
        && addTotal(store, QStringLiteral("S4"), QStringLiteral("CA"), 70.0)
        && addTotal(store, QStringLiteral("S4"), QStringLiteral("CB"), 55.0);
}

// 排名测试数据：A 学分 4，B 学分 2。
// S001：(80*4+90*2)/6 = 83.33
// S002：(85*4+70*2)/6 = 80.00
// S003：(90*4+60*2)/6 = 80.00
// S004：(70*4+95*2)/6 = 78.33（若按简单平均则为 82.50，可验证学分权重）
// 学生故意按非学号顺序插入，验证同分按学号升序、并列后跳号：1、2、2、4。
bool buildRankingStore(DataStore &store)
{
    return addStudent(store, QStringLiteral("S004"), QStringLiteral("赵六"))
        && addStudent(store, QStringLiteral("S003"), QStringLiteral("王五"))
        && addStudent(store, QStringLiteral("S002"), QStringLiteral("李四"))
        && addStudent(store, QStringLiteral("S001"), QStringLiteral("张三"))
        && addCourse(store, QStringLiteral("A"), QStringLiteral("高等数学"), 4.0)
        && addCourse(store, QStringLiteral("B"), QStringLiteral("大学英语"), 2.0)
        && addTotal(store, QStringLiteral("S001"), QStringLiteral("A"), 80.0)
        && addTotal(store, QStringLiteral("S001"), QStringLiteral("B"), 90.0)
        && addTotal(store, QStringLiteral("S002"), QStringLiteral("A"), 85.0)
        && addTotal(store, QStringLiteral("S002"), QStringLiteral("B"), 70.0)
        && addTotal(store, QStringLiteral("S003"), QStringLiteral("A"), 90.0)
        && addTotal(store, QStringLiteral("S003"), QStringLiteral("B"), 60.0)
        && addTotal(store, QStringLiteral("S004"), QStringLiteral("A"), 70.0)
        && addTotal(store, QStringLiteral("S004"), QStringLiteral("B"), 95.0);
}

QString cellText(QTableWidget *table, int row, int column)
{
    if (!table) {
        return QStringLiteral("<null table>");
    }
    const QTableWidgetItem *item = table->item(row, column);
    return item ? item->text() : QStringLiteral("<null item>");
}

QString labelText(QWidget &page, const char *objectName)
{
    auto *label = page.findChild<QLabel *>(QString::fromLatin1(objectName));
    return label ? label->text() : QStringLiteral("<missing label>");
}

QTableWidget *tableOf(QWidget &page, const char *objectName)
{
    return page.findChild<QTableWidget *>(QString::fromLatin1(objectName));
}

void selectCombo(QWidget &page, const char *objectName, const QString &data)
{
    auto *combo = page.findChild<QComboBox *>(QString::fromLatin1(objectName));
    QVERIFY2(combo, objectName);
    if (data.isEmpty()) {
        combo->setCurrentIndex(0);
        return;
    }
    const int index = combo->findData(data);
    QVERIFY2(index >= 0,
             qPrintable(QStringLiteral("combo %1 missing data %2")
                            .arg(QString::fromLatin1(objectName), data)));
    combo->setCurrentIndex(index);
}

void selectStudent(QWidget &page, const QString &studentId)
{
    selectCombo(page, "studentFilterCombo", studentId);
}

void selectCourse(QWidget &page, const QString &courseId)
{
    selectCombo(page, "courseFilterCombo", courseId);
}

void setSearch(QWidget &page, const QString &text)
{
    auto *edit = page.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    QVERIFY(edit);
    edit->setText(text);
}

void setRange(QWidget &page, double minimum, double maximum)
{
    auto *minSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("minTotalSpinBox"));
    auto *maxSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("maxTotalSpinBox"));
    QVERIFY(minSpin && maxSpin);
    minSpin->setValue(minimum);
    maxSpin->setValue(maximum);
}

void verifyDistribution(QWidget &page, const QList<int> &expectedCounts)
{
    auto *table = tableOf(page, "distributionTable");
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 5);
    QCOMPARE(table->columnCount(), 4);
    const QStringList grades{
        QStringLiteral("优秀"),
        QStringLiteral("良好"),
        QStringLiteral("中等"),
        QStringLiteral("及格"),
        QStringLiteral("不及格")};
    const QStringList ranges{
        QStringLiteral("90 ≤ 总评 ≤ 100"),
        QStringLiteral("80 ≤ 总评 < 90"),
        QStringLiteral("70 ≤ 总评 < 80"),
        QStringLiteral("60 ≤ 总评 < 70"),
        QStringLiteral("0 ≤ 总评 < 60")};
    QCOMPARE(expectedCounts.size(), 5);
    int total = 0;
    for (int count : expectedCounts) {
        total += count;
    }
    for (int row = 0; row < 5; ++row) {
        QCOMPARE(cellText(table, row, 0), grades.at(row));
        QCOMPARE(cellText(table, row, 1), ranges.at(row));
        if (total == 0) {
            QCOMPARE(cellText(table, row, 2), QStringLiteral("暂无成绩"));
            QCOMPARE(cellText(table, row, 3), QStringLiteral("暂无成绩"));
        } else {
            QCOMPARE(cellText(table, row, 2),
                     QString::number(expectedCounts.at(row)));
            const QString percent = QString::number(
                expectedCounts.at(row) * 100.0 / total, 'f', 2)
                + QLatin1Char('%');
            QCOMPARE(cellText(table, row, 3), percent);
        }
    }
}

void verifyEmptyCurrentResult(QWidget &page)
{
    auto *scoreTable = tableOf(page, "scoreTable");
    auto *failTable = tableOf(page, "failTable");
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(scoreTable && failTable && rankTable);
    QCOMPARE(scoreTable->rowCount(), 0);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("0"));
    QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("暂无成绩"));
    QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("暂无成绩"));
    QCOMPARE(labelText(page, "minLabel"), QStringLiteral("暂无成绩"));
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("暂无成绩"));
    QCOMPARE(failTable->rowCount(), 0);
    QCOMPARE(labelText(page, "failHintLabel"), QStringLiteral("暂无成绩"));
    verifyDistribution(page, {0, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 0);
    QCOMPARE(labelText(page, "rankHintLabel"), QStringLiteral("暂无成绩"));
    auto *emptyHint = page.findChild<QLabel *>(QStringLiteral("emptyHintLabel"));
    QVERIFY(emptyHint);
    QVERIFY(emptyHint->isVisible());
}

void verifyRankRow(QTableWidget *table, int row, const QString &rank,
                   const QString &studentId, const QString &name,
                   const QString &average)
{
    QVERIFY(table);
    QCOMPARE(cellText(table, row, 0), rank);
    QCOMPARE(cellText(table, row, 1), studentId);
    QCOMPARE(cellText(table, row, 2), name);
    QCOMPARE(cellText(table, row, 3), average);
}

QString fingerprint(const DataStore &store)
{
    QStringList lines;
    for (const Student &student : store.students()) {
        lines << QStringLiteral("S|%1|%2|%3|%4").arg(
            student.id, student.name, student.className, student.major);
    }
    for (const Course &course : store.courses()) {
        lines << QStringLiteral("C|%1|%2|%3|%4|%5|%6|%7").arg(
            course.id, course.name)
                     .arg(course.credit, 0, 'g', 17)
                     .arg(course.usualWeight, 0, 'g', 17)
                     .arg(course.labWeight, 0, 'g', 17)
                     .arg(course.midtermWeight, 0, 'g', 17)
                     .arg(course.finalWeight, 0, 'g', 17);
    }
    for (const ScoreRecord &score : store.scores()) {
        lines << QStringLiteral("R|%1|%2|%3|%4|%5|%6").arg(
            score.studentId, score.courseId)
                     .arg(score.usual, 0, 'g', 17)
                     .arg(score.lab, 0, 'g', 17)
                     .arg(score.midterm, 0, 'g', 17)
                     .arg(score.finalExam, 0, 'g', 17);
    }
    const WarningRule rule = store.warningRule();
    lines << QStringLiteral("W|%1|%2|%3")
                 .arg(rule.passLine, 0, 'g', 17)
                 .arg(rule.averageLine, 0, 'g', 17)
                 .arg(rule.failCountLine);
    return lines.join(QLatin1Char('\n'));
}

struct ExportOutcome
{
    QStringList messages;
    QStringList nameFilters;
    bool sawFileDialog = false;
};

// 通过真实按钮触发导出；自动应答文件对话框与消息框。
ExportOutcome clickExport(QWidget &page, const QString &targetPath)
{
    ExportOutcome outcome;
    auto *button = page.findChild<QPushButton *>(QStringLiteral("exportExcelButton"));
    if (!button) {
        outcome.messages << QStringLiteral("<missing export button>");
        return outcome;
    }

    QTimer closer;
    closer.setInterval(10);
    QObject::connect(&closer, &QTimer::timeout, &page,
                     [&outcome, targetPath]() {
                         const QWidgetList topLevels = QApplication::topLevelWidgets();
                         for (QWidget *widget : topLevels) {
                             if (auto *dialog = qobject_cast<QFileDialog *>(widget)) {
                                 if (!dialog->isVisible()) {
                                     continue;
                                 }
                                 outcome.sawFileDialog = true;
                                 outcome.nameFilters = dialog->nameFilters();
                                 if (targetPath.isEmpty()) {
                                     static_cast<QDialog *>(dialog)->reject();
                                 } else {
                                     dialog->selectFile(targetPath);
                                     static_cast<QDialog *>(dialog)->accept();
                                 }
                             } else if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                                 if (box->isVisible()) {
                                     outcome.messages.append(box->text());
                                     box->accept();
                                 }
                             }
                         }
                     });

    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &page, [&outcome]() {
        outcome.messages << QStringLiteral("<watchdog>");
        const QWidgetList topLevels = QApplication::topLevelWidgets();
        for (QWidget *widget : topLevels) {
            if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                if (box->isVisible()) {
                    box->accept();
                }
            } else if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                if (dialog->isVisible()) {
                    dialog->reject();
                }
            }
        }
    });
    watchdog.start(8000);
    closer.start();
    button->click();
    closer.stop();
    watchdog.stop();
    return outcome;
}

} // namespace

class QueryPageTest : public QObject
{
    Q_OBJECT

private slots:
    void fixedGradeBoundariesUseRawTotal();
    void distributionCountsFollowAllFilters();
    void rangeFilterIsInclusiveAndRejectsInvalidRange();
    void rankingUsesFilteredCreditsAndCompetitionOrder();
    void rankingTiesUseDisplayedTwoDecimals();
    void permissionsLimitDataButKeepAllTablesReadOnly();
    void emptyAndNoScoreStatesAreSafe();
    void autoRefreshKeepsFilterInputs();
    void passLineAndFixedDistributionStaySeparate();
    void excelExportMatchesCurrentResult();
    void excelExportHandlesExtensionCancelEmptyAndFailure();
    void columnsFitAndKeepManualWidths();
    void secondClickClearsSelection();
    void newSectionsRemainVisibleAtWindowSize();
};

void QueryPageTest::fixedGradeBoundariesUseRawTotal()
{
    DataStore store;
    QVERIFY(addStudent(store, QStringLiteral("S1"), QStringLiteral("测试学生")));
    const QList<double> totals{90.00, 89.99, 80.00, 79.99, 70.00, 69.99,
                               60.00, 59.99, 100.00, 0.00, 89.999};
    for (int i = 0; i < totals.size(); ++i) {
        const QString courseId = QStringLiteral("C%1").arg(
            i + 1, 2, 10, QLatin1Char('0'));
        QVERIFY(addCourse(store, courseId,
                          QStringLiteral("课程%1").arg(i + 1), 1.0));
        QVERIFY(addTotal(store, QStringLiteral("S1"), courseId, totals.at(i)));
    }

    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    // 90/80/70/60 及紧邻下方值全部归入正确等级；
    // 89.999 虽显示为 90.00，但按原始值属于良好。
    verifyDistribution(page, {2, 3, 2, 2, 2});
    auto *scoreTable = tableOf(page, "scoreTable");
    QVERIFY(scoreTable);
    QCOMPARE(scoreTable->rowCount(), 11);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("11"));

    bool foundRawBoundary = false;
    for (int row = 0; row < scoreTable->rowCount(); ++row) {
        if (cellText(scoreTable, row, 2) == QStringLiteral("C11")) {
            foundRawBoundary = true;
            QCOMPARE(cellText(scoreTable, row, 8), QStringLiteral("90.00"));
        }
    }
    QVERIFY(foundRawBoundary);
}

void QueryPageTest::distributionCountsFollowAllFilters()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    auto *scoreTable = tableOf(page, "scoreTable");
    QVERIFY(scoreTable);
    QCOMPARE(scoreTable->rowCount(), 8);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("8"));
    verifyDistribution(page, {2, 2, 2, 1, 1});

    // 单个学生：S1 有 95（优秀）和 85（良好）。
    selectStudent(page, QStringLiteral("S1"));
    QCOMPARE(scoreTable->rowCount(), 2);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("2"));
    verifyDistribution(page, {1, 1, 0, 0, 0});
    auto *distTable = tableOf(page, "distributionTable");
    QVERIFY(distTable);
    // 人数为 0 的等级仍显示，并显示 0 与 0.00%。
    QCOMPARE(cellText(distTable, 2, 2), QStringLiteral("0"));
    QCOMPARE(cellText(distTable, 2, 3), QStringLiteral("0.00%"));
    QCOMPARE(cellText(distTable, 4, 3), QStringLiteral("0.00%"));

    // 单个课程 CA：95、90、80、70 → 优秀 2、良好 1、中等 1。
    selectStudent(page, QString());
    selectCourse(page, QStringLiteral("CA"));
    QCOMPARE(scoreTable->rowCount(), 4);
    verifyDistribution(page, {2, 1, 1, 0, 0});

    // 关键字“李”只命中李四：90、75 → 优秀 1、中等 1。
    selectCourse(page, QString());
    setSearch(page, QStringLiteral("李"));
    QCOMPARE(scoreTable->rowCount(), 2);
    verifyDistribution(page, {1, 0, 1, 0, 0});

    // 总评区间 [80,90]：95/75 被排除，包含边界 90、80，共 3 条。
    setSearch(page, QString());
    setRange(page, 80.0, 90.0);
    QCOMPARE(scoreTable->rowCount(), 3);
    verifyDistribution(page, {1, 2, 0, 0, 0});

    // 区间与课程条件为 AND：CA 且在 [80,90] 内 → 90、80 两条。
    selectCourse(page, QStringLiteral("CA"));
    QCOMPARE(scoreTable->rowCount(), 2);
    verifyDistribution(page, {1, 1, 0, 0, 0});

    // 清空筛选后恢复全部 8 条。
    selectCourse(page, QString());
    selectStudent(page, QString());
    setSearch(page, QString());
    setRange(page, 0.0, 100.0);
    QCOMPARE(scoreTable->rowCount(), 8);
    verifyDistribution(page, {2, 2, 2, 1, 1});
}

void QueryPageTest::rangeFilterIsInclusiveAndRejectsInvalidRange()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    auto *scoreTable = tableOf(page, "scoreTable");
    auto *rankTable = tableOf(page, "rankTable");
    auto *failTable = tableOf(page, "failTable");
    auto *minSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("minTotalSpinBox"));
    auto *maxSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("maxTotalSpinBox"));
    auto *rangeHint = page.findChild<QLabel *>(QStringLiteral("rangeHintLabel"));
    auto *emptyHint = page.findChild<QLabel *>(QStringLiteral("emptyHintLabel"));
    QVERIFY(scoreTable && rankTable && failTable && minSpin && maxSpin
            && rangeHint && emptyHint);
    QCOMPARE(minSpin->decimals(), 2);
    QCOMPARE(maxSpin->decimals(), 2);
    QCOMPARE(minSpin->minimum(), 0.0);
    QCOMPARE(minSpin->maximum(), 100.0);
    QCOMPARE(maxSpin->minimum(), 0.0);
    QCOMPARE(maxSpin->maximum(), 100.0);
    QCOMPARE(minSpin->value(), 0.0);
    QCOMPARE(maxSpin->value(), 100.0);
    QVERIFY(!rangeHint->isVisible());

    // 恰好 90 分：包含边界，只有 S2 的 CA。
    setRange(page, 90.0, 90.0);
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 0), QStringLiteral("S2"));
    QCOMPARE(cellText(scoreTable, 0, 2), QStringLiteral("CA"));
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("1"));
    QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "minLabel"), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("100.00%"));
    QCOMPARE(failTable->rowCount(), 0);
    verifyDistribution(page, {1, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("90.00"));

    // [80,90]：85、90、80 三条，80 与 90 都包含，95/75 被排除。
    setRange(page, 80.0, 90.0);
    QCOMPARE(scoreTable->rowCount(), 3);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("3"));
    QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("85.00"));
    QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "minLabel"), QStringLiteral("80.00"));
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("100.00%"));
    QCOMPARE(failTable->rowCount(), 0);
    verifyDistribution(page, {1, 2, 0, 0, 0});
    QSet<QString> keys;
    for (int row = 0; row < scoreTable->rowCount(); ++row) {
        keys.insert(cellText(scoreTable, row, 0)
                    + QLatin1Char('/') + cellText(scoreTable, row, 2));
    }
    QVERIFY(keys.contains(QStringLiteral("S1/CB")));
    QVERIFY(keys.contains(QStringLiteral("S2/CA")));
    QVERIFY(keys.contains(QStringLiteral("S3/CA")));
    QVERIFY(!keys.contains(QStringLiteral("S1/CA")));
    QVERIFY(!keys.contains(QStringLiteral("S2/CB")));
    QVERIFY(!keys.contains(QStringLiteral("S4/CA")));
    QCOMPARE(rankTable->rowCount(), 3);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("90.00"));
    verifyRankRow(rankTable, 1, QStringLiteral("2"), QStringLiteral("S1"),
                  QStringLiteral("张三"), QStringLiteral("85.00"));
    verifyRankRow(rankTable, 2, QStringLiteral("3"), QStringLiteral("S3"),
                  QStringLiteral("王五"), QStringLiteral("80.00"));

    // 最低分 85.01 排除 85.00，仅剩 95 与 90。
    setRange(page, 85.01, 100.0);
    QCOMPARE(scoreTable->rowCount(), 2);
    verifyDistribution(page, {2, 0, 0, 0, 0});

    // 最低分 > 最高分：不自动交换，结果为空并明确提示。
    minSpin->setValue(90.0);
    maxSpin->setValue(80.0);
    QCOMPARE(minSpin->value(), 90.0);
    QCOMPARE(maxSpin->value(), 80.0);
    QVERIFY(rangeHint->isVisible());
    QVERIFY(rangeHint->text().contains(QStringLiteral("最低分不能高于最高分")));
    QVERIFY(emptyHint->isVisible());
    QVERIFY(emptyHint->text().contains(QStringLiteral("最低分不能高于最高分")));
    verifyEmptyCurrentResult(page);
    QCOMPARE(labelText(page, "studentAverageLabel"),
             QStringLiteral("学分加权平均分：—（请选择单个学生）"));

    // 无效区间时导出也不产生文件，并给出明确原因。
    const ExportOutcome invalidExport = clickExport(page, QString());
    QVERIFY(!invalidExport.sawFileDialog);
    QVERIFY2(invalidExport.messages.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("最低分不能高于最高分")),
             qPrintable(invalidExport.messages.join(QLatin1Char('\n'))));

    // 修正区间后恢复。
    setRange(page, 80.0, 90.0);
    QVERIFY(!rangeHint->isVisible());
    QVERIFY(!emptyHint->isVisible());
    QCOMPARE(scoreTable->rowCount(), 3);
    verifyDistribution(page, {1, 2, 0, 0, 0});

    // 组合：学生 S2 + 课程 CA + 关键字“李” + 区间 [80,90] → 正好 90 分一条。
    selectStudent(page, QStringLiteral("S2"));
    selectCourse(page, QStringLiteral("CA"));
    setSearch(page, QStringLiteral("李"));
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("90.00"));
    verifyDistribution(page, {1, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("90.00"));

    // 有效区间但无匹配：空状态；原“全部课程加权平均分”仍是 S2 的 81.00。
    setRange(page, 91.0, 100.0);
    verifyEmptyCurrentResult(page);
    QVERIFY(!rangeHint->isVisible());
    QVERIFY(emptyHint->text().contains(QStringLiteral("暂无成绩记录")));
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("81.00")));
}

void QueryPageTest::rankingUsesFilteredCreditsAndCompetitionOrder()
{
    DataStore store;
    QVERIFY(buildRankingStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(rankTable);
    QCOMPARE(rankTable->columnCount(), 4);
    QCOMPARE(rankTable->horizontalHeaderItem(0)->text(), QStringLiteral("排名"));
    QCOMPARE(rankTable->horizontalHeaderItem(1)->text(), QStringLiteral("学号"));
    QCOMPARE(rankTable->horizontalHeaderItem(2)->text(), QStringLiteral("姓名"));
    QCOMPARE(rankTable->horizontalHeaderItem(3)->text(),
             QStringLiteral("筛选内加权平均分"));
    QCOMPARE(int(rankTable->editTriggers()),
             int(QAbstractItemView::NoEditTriggers));
    for (int row = 0; row < rankTable->rowCount(); ++row) {
        for (int column = 0; column < rankTable->columnCount(); ++column) {
            QVERIFY(!(rankTable->item(row, column)->flags() & Qt::ItemIsEditable));
        }
    }

    // 全部数据：按筛选内加权平均分降序；80.00 同分同名次，按学号升序，之后跳号到 4。
    QCOMPARE(rankTable->rowCount(), 4);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S001"),
                  QStringLiteral("张三"), QStringLiteral("83.33"));
    verifyRankRow(rankTable, 1, QStringLiteral("2"), QStringLiteral("S002"),
                  QStringLiteral("李四"), QStringLiteral("80.00"));
    verifyRankRow(rankTable, 2, QStringLiteral("2"), QStringLiteral("S003"),
                  QStringLiteral("王五"), QStringLiteral("80.00"));
    verifyRankRow(rankTable, 3, QStringLiteral("4"), QStringLiteral("S004"),
                  QStringLiteral("赵六"), QStringLiteral("78.33"));
    QVERIFY(labelText(page, "rankHintLabel").contains(QStringLiteral("4")));

    // 单课程 A：只看 A 的分数，学分相同 → 90、85、80、70。
    selectCourse(page, QStringLiteral("A"));
    QCOMPARE(rankTable->rowCount(), 4);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S003"),
                  QStringLiteral("王五"), QStringLiteral("90.00"));
    verifyRankRow(rankTable, 1, QStringLiteral("2"), QStringLiteral("S002"),
                  QStringLiteral("李四"), QStringLiteral("85.00"));
    verifyRankRow(rankTable, 2, QStringLiteral("3"), QStringLiteral("S001"),
                  QStringLiteral("张三"), QStringLiteral("80.00"));
    verifyRankRow(rankTable, 3, QStringLiteral("4"), QStringLiteral("S004"),
                  QStringLiteral("赵六"), QStringLiteral("70.00"));
    selectCourse(page, QString());

    // 单学生 + 区间：S001 仅剩 B=90；排名变为 90.00，
    // 但原“学分加权平均分”仍调用 studentAverage()，保持全部课程的 83.33。
    selectStudent(page, QStringLiteral("S001"));
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S001"),
                  QStringLiteral("张三"), QStringLiteral("83.33"));
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("83.33")));
    setRange(page, 85.0, 100.0);
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("1"));
    verifyDistribution(page, {1, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S001"),
                  QStringLiteral("张三"), QStringLiteral("90.00"));
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("83.33")));
    QVERIFY(!labelText(page, "studentAverageLabel").contains(QStringLiteral("90.00")));

    // 全部学生 + 区间 [85,100]：只统计区间内记录：
    // S004 只算 B=95 → 95.00；S001 只算 B=90 → 90.00；
    // S003 只算 A=90 → 90.00；S002 只算 A=85 → 85.00。
    // 90.00 同分同名次并按学号升序，前三名 1、2、2、4。
    selectStudent(page, QString());
    QCOMPARE(rankTable->rowCount(), 4);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S004"),
                  QStringLiteral("赵六"), QStringLiteral("95.00"));
    verifyRankRow(rankTable, 1, QStringLiteral("2"), QStringLiteral("S001"),
                  QStringLiteral("张三"), QStringLiteral("90.00"));
    verifyRankRow(rankTable, 2, QStringLiteral("2"), QStringLiteral("S003"),
                  QStringLiteral("王五"), QStringLiteral("90.00"));
    verifyRankRow(rankTable, 3, QStringLiteral("4"), QStringLiteral("S002"),
                  QStringLiteral("李四"), QStringLiteral("85.00"));

    // 恢复区间，关键字筛选按姓名：李四 → (85*4+70*2)/6 = 80.00。
    setRange(page, 0.0, 100.0);
    setSearch(page, QStringLiteral("李"));
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("2"));
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S002"),
                  QStringLiteral("李四"), QStringLiteral("80.00"));

    // 关键字按学号：S003 → (90*4+60*2)/6 = 80.00。
    setSearch(page, QStringLiteral("S003"));
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("2"));
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S003"),
                  QStringLiteral("王五"), QStringLiteral("80.00"));
}

void QueryPageTest::rankingTiesUseDisplayedTwoDecimals()
{
    DataStore store;
    QVERIFY(addStudent(store, QStringLiteral("S012"), QStringLiteral("乙")));
    QVERIFY(addStudent(store, QStringLiteral("S011"), QStringLiteral("甲")));
    QVERIFY(addStudent(store, QStringLiteral("S013"), QStringLiteral("丙")));
    QVERIFY(addCourse(store, QStringLiteral("A"), QStringLiteral("课程A"), 4.0));
    QVERIFY(addCourse(store, QStringLiteral("B"), QStringLiteral("课程B"), 2.0));
    QVERIFY(addTotal(store, QStringLiteral("S011"), QStringLiteral("A"), 84.994));
    QVERIFY(addTotal(store, QStringLiteral("S011"), QStringLiteral("B"), 85.000));
    QVERIFY(addTotal(store, QStringLiteral("S012"), QStringLiteral("A"), 85.006));
    QVERIFY(addTotal(store, QStringLiteral("S012"), QStringLiteral("B"), 85.000));
    QVERIFY(addTotal(store, QStringLiteral("S013"), QStringLiteral("A"), 60.0));
    QVERIFY(addTotal(store, QStringLiteral("S013"), QStringLiteral("B"), 60.0));

    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    // S011 原始加权平均为 84.996，S012 为 85.004；显示都是 85.00，因此同名次，
    // 且同分按学号升序：S011、S012 同列第 1 名，S013 跳到第 3 名。
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(rankTable);
    QCOMPARE(rankTable->rowCount(), 3);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S011"),
                  QStringLiteral("甲"), QStringLiteral("85.00"));
    verifyRankRow(rankTable, 1, QStringLiteral("1"), QStringLiteral("S012"),
                  QStringLiteral("乙"), QStringLiteral("85.00"));
    verifyRankRow(rankTable, 2, QStringLiteral("3"), QStringLiteral("S013"),
                  QStringLiteral("丙"), QStringLiteral("60.00"));
}

void QueryPageTest::permissionsLimitDataButKeepAllTablesReadOnly()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    const QString before = fingerprint(store);

    const UserSession student = makeSession(
        UserRole::Student, QStringLiteral("S2"), QStringLiteral("李四"));
    QueryPage page(&store, student);
    page.show();
    QTest::qWait(20);

    auto *studentFilter = page.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
    auto *courseFilter = page.findChild<QComboBox *>(QStringLiteral("courseFilterCombo"));
    auto *search = page.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *scoreTable = tableOf(page, "scoreTable");
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(studentFilter && courseFilter && search && scoreTable && rankTable);

    // 学生视角：学生筛选只有本人且禁用，搜索隐藏，课程只列本人有成绩的课程。
    QCOMPARE(studentFilter->count(), 1);
    QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("S2"));
    QVERIFY(!studentFilter->isEnabled());
    QVERIFY(!search->isVisible());
    QCOMPARE(courseFilter->count(), 3);

    QCOMPARE(scoreTable->rowCount(), 2);
    for (int row = 0; row < scoreTable->rowCount(); ++row) {
        QCOMPARE(cellText(scoreTable, row, 0), QStringLiteral("S2"));
        QCOMPARE(cellText(scoreTable, row, 1), QStringLiteral("李四"));
    }
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("2"));
    QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("82.50"));
    QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("90.00"));
    QCOMPARE(labelText(page, "minLabel"), QStringLiteral("75.00"));
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("100.00%"));
    QCOMPARE(tableOf(page, "failTable")->rowCount(), 0);
    verifyDistribution(page, {1, 0, 1, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("81.00"));
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("81.00")));
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("李四")));
    QVERIFY(labelText(page, "rankHintLabel").contains(QStringLiteral("1")));

    // 区间筛选、分布、排名全部只在本人数据范围内计算。
    setRange(page, 80.0, 100.0);
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 0), QStringLiteral("S2"));
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("90.00"));
    verifyDistribution(page, {1, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("90.00"));
    setRange(page, 0.0, 100.0);

    // 学生视角导出当前结果也只能包含本人两条成绩。
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString xlsxPath = tempDir.filePath(QStringLiteral("student_query.xlsx"));
    const ExportOutcome exportOutcome = clickExport(page, xlsxPath);
    QVERIFY(exportOutcome.sawFileDialog);
    QVERIFY(QFile::exists(xlsxPath));
    QXlsx::Document exported(xlsxPath);
    QVERIFY(exported.isLoadPackage());
    QCOMPARE(exported.sheetNames(), QStringList{QStringLiteral("成绩明细")});
    QCOMPARE(exported.dimension().lastRow(), 3);
    QCOMPARE(exported.dimension().lastColumn(), 9);
    QSet<QString> exportedCourses;
    for (int row = 2; row <= 3; ++row) {
        QCOMPARE(exported.read(row, 1).toString(), QStringLiteral("S2"));
        QCOMPARE(exported.read(row, 2).toString(), QStringLiteral("李四"));
        exportedCourses.insert(exported.read(row, 3).toString());
    }
    QVERIFY(exportedCourses.contains(QStringLiteral("CA")));
    QVERIFY(exportedCourses.contains(QStringLiteral("CB")));
    QCOMPARE(exportedCourses.size(), 2);

    // 重复刷新不会越权或崩溃。
    for (int i = 0; i < 3; ++i) {
        QMetaObject::invokeMethod(&page, "refresh", Qt::DirectConnection);
    }
    QCOMPARE(scoreTable->rowCount(), 2);
    for (int row = 0; row < scoreTable->rowCount(); ++row) {
        QCOMPARE(cellText(scoreTable, row, 0), QStringLiteral("S2"));
    }
    QCOMPARE(rankTable->rowCount(), 1);

    // 所有表格只读，页面操作前后 DataStore 完全一致。
    const QList<QTableWidget *> tables{
        scoreTable, tableOf(page, "failTable"),
        tableOf(page, "distributionTable"), rankTable};
    for (QTableWidget *table : tables) {
        QVERIFY(table);
        QCOMPARE(int(table->editTriggers()),
                 int(QAbstractItemView::NoEditTriggers));
        for (int row = 0; row < table->rowCount(); ++row) {
            for (int column = 0; column < table->columnCount(); ++column) {
                if (const QTableWidgetItem *item = table->item(row, column)) {
                    QVERIFY(!(item->flags() & Qt::ItemIsEditable));
                }
            }
        }
    }
    QCOMPARE(fingerprint(store), before);

    // 老师、辅导员、管理员均可查看全部数据，且只读。
    for (UserRole role : {UserRole::Teacher, UserRole::Counselor, UserRole::Admin}) {
        const UserSession session = makeSession(role);
        QueryPage fullPage(&store, session);
        fullPage.show();
        QTest::qWait(20);
        auto *sf = fullPage.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
        auto *cf = fullPage.findChild<QComboBox *>(QStringLiteral("courseFilterCombo"));
        auto *se = fullPage.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
        auto *st = tableOf(fullPage, "scoreTable");
        auto *rt = tableOf(fullPage, "rankTable");
        QVERIFY(sf && cf && se && st && rt);
        QCOMPARE(sf->count(), 6); // 全部学生 + 5 名学生
        QVERIFY(sf->isEnabled());
        QVERIFY(se->isVisible());
        QCOMPARE(cf->count(), 3); // 全部课程 + 2 门课程
        QCOMPARE(st->rowCount(), 8);
        QCOMPARE(labelText(fullPage, "countLabel"), QStringLiteral("8"));
        verifyDistribution(fullPage, {2, 2, 2, 1, 1});
        QCOMPARE(rt->rowCount(), 4); // S5 没有记录，不进入排名
        // 全部课程加权：S1 89.00、S2 81.00、S3 68.00、S4 61.00。
        verifyRankRow(rt, 0, QStringLiteral("1"), QStringLiteral("S1"),
                      QStringLiteral("张三"), QStringLiteral("89.00"));
        verifyRankRow(rt, 1, QStringLiteral("2"), QStringLiteral("S2"),
                      QStringLiteral("李四"), QStringLiteral("81.00"));
        verifyRankRow(rt, 2, QStringLiteral("3"), QStringLiteral("S3"),
                      QStringLiteral("王五"), QStringLiteral("68.00"));
        verifyRankRow(rt, 3, QStringLiteral("4"), QStringLiteral("S4"),
                      QStringLiteral("赵六"), QStringLiteral("61.00"));
        QCOMPARE(fingerprint(store), before);
    }
}

void QueryPageTest::emptyAndNoScoreStatesAreSafe()
{
    {
        DataStore store;
        QueryPage page(&store, adminSession());
        page.show();
        QTest::qWait(20);

        auto *studentFilter = page.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
        auto *courseFilter = page.findChild<QComboBox *>(QStringLiteral("courseFilterCombo"));
        QVERIFY(studentFilter && courseFilter);
        QCOMPARE(studentFilter->count(), 1);
        QCOMPARE(studentFilter->itemText(0), QStringLiteral("全部学生"));
        QCOMPARE(courseFilter->count(), 1);
        QCOMPARE(courseFilter->itemText(0), QStringLiteral("全部课程"));
        verifyEmptyCurrentResult(page);
        QVERIFY(labelText(page, "studentAverageLabel").contains(
            QStringLiteral("请选择单个学生")));
        QVERIFY(labelText(page, "emptyHintLabel").contains(
            QStringLiteral("暂无成绩记录")));

        for (int i = 0; i < 5; ++i) {
            QMetaObject::invokeMethod(&page, "refresh", Qt::DirectConnection);
        }
        QTest::qWait(10);
        verifyEmptyCurrentResult(page);
    }

    {
        DataStore store;
        QVERIFY(addStudent(store, QStringLiteral("S1"), QStringLiteral("甲")));
        QVERIFY(addStudent(store, QStringLiteral("S2"), QStringLiteral("乙")));
        QVERIFY(addCourse(store, QStringLiteral("CA"), QStringLiteral("课程A"), 2.0));
        QueryPage page(&store, adminSession());
        page.show();
        QTest::qWait(20);
        auto *studentFilter = page.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
        QVERIFY(studentFilter);
        QCOMPARE(studentFilter->count(), 3);
        verifyEmptyCurrentResult(page);

        selectStudent(page, QStringLiteral("S1"));
        verifyEmptyCurrentResult(page);
        QVERIFY(labelText(page, "studentAverageLabel").contains(
            QStringLiteral("暂无成绩")));
        QVERIFY(labelText(page, "studentAverageLabel").contains(
            QStringLiteral("S1")));

        // 数据变化自动刷新，并保留当前学生筛选。
        QVERIFY(addTotal(store, QStringLiteral("S1"), QStringLiteral("CA"), 88.0));
        QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("S1"));
        auto *scoreTable = tableOf(page, "scoreTable");
        QCOMPARE(scoreTable->rowCount(), 1);
        QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("88.00"));
        QCOMPARE(labelText(page, "countLabel"), QStringLiteral("1"));
        QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("88.00"));
        QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("88.00"));
        QCOMPARE(labelText(page, "minLabel"), QStringLiteral("88.00"));
        QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("100.00%"));
        verifyDistribution(page, {0, 1, 0, 0, 0});
        auto *rankTable = tableOf(page, "rankTable");
        QCOMPARE(rankTable->rowCount(), 1);
        verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S1"),
                      QStringLiteral("甲"), QStringLiteral("88.00"));
        QVERIFY(labelText(page, "studentAverageLabel").contains(
            QStringLiteral("88.00")));

        // 删除成绩后回到空状态。
        QString error;
        QVERIFY(store.removeScore(QStringLiteral("S1"), QStringLiteral("CA"), &error));
        verifyEmptyCurrentResult(page);
        QVERIFY(labelText(page, "studentAverageLabel").contains(
            QStringLiteral("暂无成绩")));
    }
}

void QueryPageTest::autoRefreshKeepsFilterInputs()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    auto *studentFilter = page.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
    auto *courseFilter = page.findChild<QComboBox *>(QStringLiteral("courseFilterCombo"));
    auto *search = page.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *minSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("minTotalSpinBox"));
    auto *maxSpin = page.findChild<QDoubleSpinBox *>(QStringLiteral("maxTotalSpinBox"));
    auto *scoreTable = tableOf(page, "scoreTable");
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(studentFilter && courseFilter && search && minSpin && maxSpin
            && scoreTable && rankTable);

    selectStudent(page, QStringLiteral("S2"));
    selectCourse(page, QStringLiteral("CA"));
    setSearch(page, QStringLiteral("李"));
    setRange(page, 88.0, 92.0);
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("90.00"));

    // 修改成绩：changed → refresh；所有筛选输入保持不变。
    QVERIFY(addTotal(store, QStringLiteral("S2"), QStringLiteral("CA"), 91.0));
    QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("S2"));
    QCOMPARE(courseFilter->currentData().toString(), QStringLiteral("CA"));
    QCOMPARE(search->text(), QStringLiteral("李"));
    QCOMPARE(minSpin->value(), 88.0);
    QCOMPARE(maxSpin->value(), 92.0);
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("91.00"));
    QCOMPARE(labelText(page, "countLabel"), QStringLiteral("1"));
    QCOMPARE(labelText(page, "averageLabel"), QStringLiteral("91.00"));
    QCOMPARE(labelText(page, "maxLabel"), QStringLiteral("91.00"));
    QCOMPARE(labelText(page, "minLabel"), QStringLiteral("91.00"));
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("100.00%"));
    verifyDistribution(page, {1, 0, 0, 0, 0});
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("91.00"));

    // 新增一条不在当前课程筛选内的成绩：当前结果不变，排名也只算当前结果。
    QVERIFY(addTotal(store, QStringLiteral("S2"), QStringLiteral("CB"), 95.0));
    QCOMPARE(scoreTable->rowCount(), 1);
    QCOMPARE(cellText(scoreTable, 0, 8), QStringLiteral("91.00"));
    QCOMPARE(rankTable->rowCount(), 1);
    verifyRankRow(rankTable, 0, QStringLiteral("1"), QStringLiteral("S2"),
                  QStringLiteral("李四"), QStringLiteral("91.00"));
    QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("S2"));
    QCOMPARE(courseFilter->currentData().toString(), QStringLiteral("CA"));
    QCOMPARE(minSpin->value(), 88.0);
    QCOMPARE(maxSpin->value(), 92.0);

    // 删除 CA 成绩后当前结果为空，但课程筛选仍为 CA；原学生平均分按全部课程
    // 显示 95.00（仅剩 CB），不会被误判为“暂无成绩”。
    QString error;
    QVERIFY(store.removeScore(QStringLiteral("S2"), QStringLiteral("CA"), &error));
    verifyEmptyCurrentResult(page);
    QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("S2"));
    QCOMPARE(courseFilter->currentData().toString(), QStringLiteral("CA"));
    QCOMPARE(search->text(), QStringLiteral("李"));
    QCOMPARE(minSpin->value(), 88.0);
    QCOMPARE(maxSpin->value(), 92.0);
    QVERIFY(labelText(page, "studentAverageLabel").contains(QStringLiteral("95.00")));
}

void QueryPageTest::passLineAndFixedDistributionStaySeparate()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    auto *distributionGroup = page.findChild<QGroupBox *>(
        QStringLiteral("distributionGroup"));
    QVERIFY(distributionGroup);
    QCOMPARE(distributionGroup->title(), QStringLiteral("五级分布（固定标准）"));
    bool foundPassLineLabel = false;
    bool foundFixedTitle = false;
    for (QLabel *label : page.findChildren<QLabel *>()) {
        if (label->text().contains(QStringLiteral("及格率（当前预警及格线）"))) {
            foundPassLineLabel = true;
        }
    }
    for (QGroupBox *group : page.findChildren<QGroupBox *>()) {
        if (group->title().contains(QStringLiteral("当前预警及格线"))) {
            foundFixedTitle = true;
        }
    }
    QVERIFY(foundPassLineLabel);
    QVERIFY(foundFixedTitle);

    verifyDistribution(page, {2, 2, 2, 1, 1});
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("87.50%"));
    QCOMPARE(tableOf(page, "failTable")->rowCount(), 1);

    WarningRule rule = store.warningRule();
    rule.passLine = 80.0;
    QVERIFY(store.setWarningRule(rule));
    verifyDistribution(page, {2, 2, 2, 1, 1});
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("50.00%"));
    QCOMPARE(tableOf(page, "failTable")->rowCount(), 4);

    rule.passLine = 90.0;
    QVERIFY(store.setWarningRule(rule));
    verifyDistribution(page, {2, 2, 2, 1, 1});
    QCOMPARE(labelText(page, "passRateLabel"), QStringLiteral("25.00%"));
    QCOMPARE(tableOf(page, "failTable")->rowCount(), 6);
}

void QueryPageTest::excelExportMatchesCurrentResult()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);
    const QString before = fingerprint(store);

    setRange(page, 80.0, 90.0);
    QCOMPARE(tableOf(page, "scoreTable")->rowCount(), 3);
    auto *exportButton = page.findChild<QPushButton *>(
        QStringLiteral("exportExcelButton"));
    QVERIFY(exportButton);
    QCOMPARE(exportButton->text(), QStringLiteral("导出 Excel"));
    QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("exportCsvButton")));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString xlsxPath = tempDir.filePath(QStringLiteral("query_export.xlsx"));
    const ExportOutcome outcome = clickExport(page, xlsxPath);
    QVERIFY(outcome.sawFileDialog);
    QVERIFY(outcome.nameFilters.contains(
        QStringLiteral("Excel 工作簿 (*.xlsx)")));
    QVERIFY(QFile::exists(xlsxPath));
    QVERIFY2(outcome.messages.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("已导出 3 条记录")),
             qPrintable(outcome.messages.join(QLatin1Char('\n'))));

    QFile file(xlsxPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray magic = file.read(4);
    file.close();
    QCOMPARE(magic, QByteArray::fromHex("504b0304")); // ZIP/OOXML 容器头

    QXlsx::Document exported(xlsxPath);
    QVERIFY(exported.isLoadPackage());
    QCOMPARE(exported.sheetNames(), QStringList{QStringLiteral("成绩明细")});
    const QXlsx::CellRange dimension = exported.dimension();
    QCOMPARE(dimension.firstRow(), 1);
    QCOMPARE(dimension.lastRow(), 4); // 表头 + 当前筛选结果的 3 条记录
    QCOMPARE(dimension.firstColumn(), 1);
    QCOMPARE(dimension.lastColumn(), 9);
    QXlsx::ZipReader zip(xlsxPath);
    QVERIFY(zip.exists());
    const QByteArray sheetXml =
        zip.fileData(QStringLiteral("xl/worksheets/sheet1.xml"));
    QVERIFY(sheetXml.contains("state=\"frozen\""));
    QVERIFY(sheetXml.contains("ySplit=\"1\""));
    QVERIFY(sheetXml.contains("<autoFilter ref=\"A1:I4\"/>"));

    const QStringList headers{
        QStringLiteral("学号"), QStringLiteral("姓名"),
        QStringLiteral("课程号"), QStringLiteral("课程名"),
        QStringLiteral("平时"), QStringLiteral("实验"),
        QStringLiteral("期中"), QStringLiteral("期末"),
        QStringLiteral("总评")};
    for (int column = 1; column <= headers.size(); ++column) {
        QCOMPARE(exported.read(1, column).toString(), headers.at(column - 1));
        const auto headerCell = exported.cellAt(1, column);
        QVERIFY(headerCell);
        QVERIFY(headerCell->format().fontBold());
    }
    QVERIFY(exported.columnWidth(1) > 8.0);
    QVERIFY(exported.columnWidth(4) > exported.columnWidth(5));

    const QMap<QString, QString> expectedNames{
        {QStringLiteral("S1"), QStringLiteral("张三")},
        {QStringLiteral("S2"), QStringLiteral("李四")},
        {QStringLiteral("S3"), QStringLiteral("王五")}};
    const QMap<QString, QString> expectedCourses{
        {QStringLiteral("S1"), QStringLiteral("CB")},
        {QStringLiteral("S2"), QStringLiteral("CA")},
        {QStringLiteral("S3"), QStringLiteral("CA")}};
    const QMap<QString, double> expectedTotals{
        {QStringLiteral("S1"), 85.0},
        {QStringLiteral("S2"), 90.0},
        {QStringLiteral("S3"), 80.0}};
    QSet<QString> exportedStudents;
    for (int row = 2; row <= 4; ++row) {
        const QString studentId = exported.read(row, 1).toString();
        QVERIFY(expectedNames.contains(studentId));
        exportedStudents.insert(studentId);
        QCOMPARE(exported.read(row, 2).toString(), expectedNames.value(studentId));
        QCOMPARE(exported.read(row, 3).toString(), expectedCourses.value(studentId));
        QVERIFY(!exported.read(row, 4).toString().isEmpty());
        const double expectedTotal = expectedTotals.value(studentId);
        for (int column = 5; column <= 9; ++column) {
            const auto cell = exported.cellAt(row, column);
            QVERIFY(cell);
            QCOMPARE(cell->cellType(), QXlsx::Cell::NumberType);
            QCOMPARE(cell->format().numberFormatIndex(), 2); // 内置格式 0.00
            const double expected = column >= 8 ? expectedTotal : 0.0;
            const double actual = exported.read(row, column).toDouble();
            QVERIFY2(qAbs(actual - expected) < 1e-9,
                     qPrintable(QStringLiteral("row=%1 col=%2 value=%3")
                                    .arg(row).arg(column)
                                    .arg(actual)));
        }
    }
    QCOMPARE(exportedStudents.size(), 3);
    QVERIFY(exportedStudents.contains(QStringLiteral("S1")));
    QVERIFY(exportedStudents.contains(QStringLiteral("S2")));
    QVERIFY(exportedStudents.contains(QStringLiteral("S3")));
    QCOMPARE(fingerprint(store), before);
}

void QueryPageTest::excelExportHandlesExtensionCancelEmptyAndFailure()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    // 用户未写扩展名时补 .xlsx，生成的仍是可读的 Excel 工作簿。
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString basePath =
        tempDir.filePath(QStringLiteral("auto_extension_result"));
    const ExportOutcome extensionOutcome = clickExport(page, basePath);
    QVERIFY(extensionOutcome.sawFileDialog);
    QVERIFY(extensionOutcome.nameFilters.contains(
        QStringLiteral("Excel 工作簿 (*.xlsx)")));
    const QString xlsxPath = basePath + QStringLiteral(".xlsx");
    QVERIFY(QFile::exists(xlsxPath));
    QVERIFY(!QFile::exists(basePath));
    QVERIFY2(extensionOutcome.messages.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("已导出 8 条记录")),
             qPrintable(extensionOutcome.messages.join(QLatin1Char('\n'))));
    QXlsx::Document exported(xlsxPath);
    QVERIFY(exported.isLoadPackage());
    QCOMPARE(exported.dimension().lastRow(), 9); // 表头 + 全部 8 条成绩

    // 取消文件对话框：不生成文件，也不显示导出成功提示。
    QTemporaryDir cancelDir;
    QVERIFY(cancelDir.isValid());
    const QStringList beforeCancel =
        QDir(cancelDir.path()).entryList(QDir::Files);
    const ExportOutcome cancelOutcome = clickExport(page, QString());
    QVERIFY(cancelOutcome.sawFileDialog);
    QCOMPARE(QDir(cancelDir.path()).entryList(QDir::Files), beforeCancel);
    QVERIFY(!cancelOutcome.messages.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("已导出")));

    // 没有成绩：不发文件对话框，不产生文件，并保留空数据提示。
    DataStore emptyStore;
    QVERIFY(addStudent(emptyStore, QStringLiteral("S9"),
                       QStringLiteral("无成绩学生")));
    QueryPage emptyPage(&emptyStore, adminSession());
    emptyPage.show();
    QTest::qWait(20);
    const QString emptyPath = cancelDir.filePath(QStringLiteral("empty.xlsx"));
    const ExportOutcome emptyOutcome = clickExport(emptyPage, emptyPath);
    QVERIFY(!emptyOutcome.sawFileDialog);
    QVERIFY2(emptyOutcome.messages.join(QLatin1Char('\n'))
                 .contains(QStringLiteral("当前没有可导出的成绩记录")),
             qPrintable(emptyOutcome.messages.join(QLatin1Char('\n'))));
    QVERIFY(!QFile::exists(emptyPath));

    // 文件不可写：保留写入失败提示，不误报成功。
    QTemporaryDir failDir;
    QVERIFY(failDir.isValid());
    const QString lockedPath =
        failDir.filePath(QStringLiteral("missing_folder/export.xlsx"));
    const ExportOutcome failOutcome = clickExport(page, lockedPath);
    QVERIFY(failOutcome.sawFileDialog);
    const QString failMessages = failOutcome.messages.join(QLatin1Char('\n'));
    QVERIFY2(failMessages.contains(QStringLiteral("无法写入 Excel 文件")),
             qPrintable(failMessages));
    QVERIFY(!failMessages.contains(QStringLiteral("已导出")));
}

void QueryPageTest::columnsFitAndKeepManualWidths()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(50);

    const auto verifyFit = [](QTableWidget *table, int first, int last) {
        QVERIFY(table);
        QHeaderView *header = table->horizontalHeader();
        const QFontMetrics headerMetrics(header->font());
        const QFontMetrics cellMetrics(table->font());
        for (int column = first; column <= last; ++column) {
            int needed = qMax(
                header->sectionSizeHint(column),
                headerMetrics.horizontalAdvance(
                    table->horizontalHeaderItem(column)
                        ? table->horizontalHeaderItem(column)->text()
                        : QString()));
            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->isRowHidden(row)) {
                    continue;
                }
                const QTableWidgetItem *item = table->item(row, column);
                if (item) {
                    needed = qMax(needed,
                                  cellMetrics.horizontalAdvance(item->text()));
                }
            }
            QVERIFY2(table->columnWidth(column) >= needed,
                     qPrintable(QStringLiteral("列 %1 宽度 %2 < 所需 %3")
                                    .arg(column)
                                    .arg(table->columnWidth(column))
                                    .arg(needed)));
        }
    };

    const auto dragAndVerifyKept = [](QTableWidget *table, QWidget *page,
                                      int column) {
        QHeaderView *header = table->horizontalHeader();
        const int before = table->columnWidth(column);
        const QPoint start(header->sectionPosition(column) + before - 1,
                           header->height() / 2);
        const QPoint end = start + QPoint(28, 0);
        QTest::mousePress(header->viewport(), Qt::LeftButton,
                          Qt::NoModifier, start);
        QTest::mouseMove(header->viewport(), end, 10);
        QTest::mouseRelease(header->viewport(), Qt::LeftButton,
                            Qt::NoModifier, end);
        QTest::qWait(30);
        const int manualWidth = table->columnWidth(column);
        QVERIFY2(manualWidth > before,
                 qPrintable(QStringLiteral("列 %1 拖动前 %2，拖动后 %3")
                                .arg(column).arg(before).arg(manualWidth)));
        QMetaObject::invokeMethod(page, "refresh", Qt::DirectConnection);
        QTest::qWait(20);
        QCOMPARE(table->columnWidth(column), manualWidth);
    };

    auto *scoreTable = tableOf(page, "scoreTable");
    auto *failTable = tableOf(page, "failTable");
    auto *distributionTable = tableOf(page, "distributionTable");
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(scoreTable && failTable && distributionTable && rankTable);

    verifyFit(scoreTable, 0, 7);
    verifyFit(failTable, 0, 2);
    verifyFit(distributionTable, 0, 2);
    verifyFit(rankTable, 0, 2);

    dragAndVerifyKept(scoreTable, &page, 0);
    dragAndVerifyKept(failTable, &page, 0);
    dragAndVerifyKept(distributionTable, &page, 0);
    dragAndVerifyKept(rankTable, &page, 0);
}

void QueryPageTest::secondClickClearsSelection()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.show();
    QTest::qWait(40);

    const auto verifySecondClickClears = [](QTableWidget *table, int row,
                                            int column) {
        QVERIFY(table);
        const QTableWidgetItem *item = table->item(row, column);
        QVERIFY(item);
        const QPoint point = table->visualItemRect(item).center();
        table->clearSelection();
        QTest::qWait(10);
        QTest::mouseClick(table->viewport(), Qt::LeftButton,
                          Qt::NoModifier, point);
        QTest::qWait(20);
        QVERIFY2(!table->selectionModel()->selectedRows().isEmpty(),
                 "第一次点击没有选中行");
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QTest::mouseClick(table->viewport(), Qt::LeftButton,
                          Qt::NoModifier, point);
        QTest::qWait(20);
        QVERIFY2(table->selectionModel()->selectedRows().isEmpty(),
                 "再次点击已选行后没有取消选择");
    };

    verifySecondClickClears(tableOf(page, "scoreTable"), 0, 0);
    verifySecondClickClears(tableOf(page, "failTable"), 0, 0);
    verifySecondClickClears(tableOf(page, "distributionTable"), 0, 0);
    verifySecondClickClears(tableOf(page, "rankTable"), 0, 1);
}

void QueryPageTest::newSectionsRemainVisibleAtWindowSize()
{
    DataStore store;
    QVERIFY(buildDistributionStore(store));
    QueryPage page(&store, adminSession());
    page.resize(1100, 620); // 接近主窗口 1100x700 去掉菜单/状态/页签后的可用区域
    page.show();
    QTest::qWait(50);

    auto *scoreTable = tableOf(page, "scoreTable");
    auto *failTable = tableOf(page, "failTable");
    auto *distributionTable = tableOf(page, "distributionTable");
    auto *rankTable = tableOf(page, "rankTable");
    QVERIFY(scoreTable && failTable && distributionTable && rankTable);
    for (QTableWidget *table : {scoreTable, failTable, distributionTable, rankTable}) {
        QVERIFY2(table->isVisible(), qPrintable(table->objectName()));
        QVERIFY2(table->height() > 60, qPrintable(table->objectName()));
    }

    // 五级分布 5 行与排名表都立即可用（首行在表格视口内可见）。
    QVERIFY(distributionTable->visualItemRect(distributionTable->item(0, 0))
                .intersects(distributionTable->viewport()->rect()));
    QVERIFY(rankTable->visualItemRect(rankTable->item(0, 0))
                .intersects(rankTable->viewport()->rect()));

    // 新增的两个区域标题与整个底部区域都落在页面可见范围内，不被布局裁掉。
    for (const char *name : {"distributionGroup", "rankingGroup"}) {
        auto *group = page.findChild<QGroupBox *>(QString::fromLatin1(name));
        QVERIFY(group);
        QVERIFY2(group->isVisible(), name);
        const QPoint bottomLeft = group->mapTo(&page, QPoint(0, group->height()));
        QVERIFY2(bottomLeft.y() <= page.height(), name);
    }
}

int main(int argc, char **argv)
{
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    QApplication app(argc, argv);
    QueryPageTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_querypage.moc"
