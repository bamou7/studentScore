#include "datastore.h"
#include "warningcalculator.h"
#include "warningpage.h"
#include "user_session.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
#include <QtTest>

#include <cmath>
#include <vector>

namespace {

const UserSession &counselorSession()
{
    static const UserSession session = []() {
        UserSession value;
        value.role = UserRole::Counselor;
        value.displayName = QStringLiteral("辅导员");
        return value;
    }();
    return session;
}

Student makeStudent(const QString &id, const QString &name)
{
    Student student;
    student.id = id;
    student.name = name;
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    return student;
}

Course makeCourse(const QString &id, const QString &name, double credit)
{
    Course course;
    course.id = id;
    course.name = name;
    course.credit = credit;
    course.usualWeight = 25.0;
    course.labWeight = 25.0;
    course.midtermWeight = 25.0;
    course.finalWeight = 25.0;
    return course;
}

bool addScore(DataStore &store,
              const QString &studentId,
              const QString &courseId,
              double score)
{
    ScoreRecord record;
    record.studentId = studentId;
    record.courseId = courseId;
    record.usual = score;
    record.lab = score;
    record.midterm = score;
    record.finalExam = score;
    return store.setScore(record);
}

bool seedScenario(DataStore &store)
{
    if (!store.addStudent(makeStudent(QStringLiteral("20260001"),
                                      QStringLiteral("张三")))
        || !store.addStudent(makeStudent(QStringLiteral("20260002"),
                                         QStringLiteral("李四")))
        || !store.addStudent(makeStudent(QStringLiteral("20260003"),
                                         QStringLiteral("王五")))
        || !store.addStudent(makeStudent(QStringLiteral("20260004"),
                                         QStringLiteral("赵六")))
        || !store.addStudent(makeStudent(QStringLiteral("20260005"),
                                         QStringLiteral("孙七")))) {
        return false;
    }

    if (!store.addCourse(makeCourse(QStringLiteral("C001"),
                                    QStringLiteral("C++程序设计"), 4.0))
        || !store.addCourse(makeCourse(QStringLiteral("C002"),
                                       QStringLiteral("高等数学"), 3.0))
        || !store.addCourse(makeCourse(QStringLiteral("C003"),
                                       QStringLiteral("大学英语"), 2.0))) {
        return false;
    }

    // 张三：全部及格，正常；李四：1 门不及格，平均 62.2222，黄色；
    // 王五：3 门不及格，平均 42.2222，红色；赵六：无成绩；
    // 孙七：1 门不及格且平均 51.1111，因平均分红色。
    return addScore(store, QStringLiteral("20260001"), QStringLiteral("C001"), 80.0)
        && addScore(store, QStringLiteral("20260001"), QStringLiteral("C002"), 70.0)
        && addScore(store, QStringLiteral("20260001"), QStringLiteral("C003"), 60.0)
        && addScore(store, QStringLiteral("20260002"), QStringLiteral("C001"), 50.0)
        && addScore(store, QStringLiteral("20260002"), QStringLiteral("C002"), 80.0)
        && addScore(store, QStringLiteral("20260002"), QStringLiteral("C003"), 60.0)
        && addScore(store, QStringLiteral("20260003"), QStringLiteral("C001"), 50.0)
        && addScore(store, QStringLiteral("20260003"), QStringLiteral("C002"), 40.0)
        && addScore(store, QStringLiteral("20260003"), QStringLiteral("C003"), 30.0)
        && addScore(store, QStringLiteral("20260005"), QStringLiteral("C001"), 40.0)
        && addScore(store, QStringLiteral("20260005"), QStringLiteral("C002"), 60.0)
        && addScore(store, QStringLiteral("20260005"), QStringLiteral("C003"), 60.0);
}

const WarningRecord *recordOf(const std::vector<WarningRecord> &records,
                              const QString &studentId)
{
    for (const WarningRecord &record : records) {
        if (record.studentId == studentId) {
            return &record;
        }
    }
    return nullptr;
}

int rowForStudent(QTableWidget *table, const QString &studentId)
{
    if (!table) {
        return -1;
    }
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, 0);
        if (item && item->text() == studentId) {
            return row;
        }
    }
    return -1;
}

} // namespace

class WarningTests : public QObject
{
    Q_OBJECT

private slots:
    void calculationRules();
    void emptyStates();
    void tableContent();
    void ruleChangeRecomputes();
    void ruleFailureShowsError();
    void rulePersistence();
    void autoRefreshOnScoreAndStudentChanges();
    void autoRefreshOnCourseChange();
    void pendingRuleEditsSurviveDataChange();
    void nullStoreIsSafe();
};

void WarningTests::calculationRules()
{
    DataStore store;
    QVERIFY(seedScenario(store));

    const std::vector<WarningRecord> records = evaluateWarnings(store);
    QCOMPARE(static_cast<int>(records.size()), 5);

    const WarningRecord *normal = recordOf(records, QStringLiteral("20260001"));
    QVERIFY(normal);
    QVERIFY(normal->level == WarningLevel::None);
    QCOMPARE(normal->failedCount, 0);
    QVERIFY(qAbs(normal->average - (650.0 / 9.0)) < 1e-9);

    const WarningRecord *yellow = recordOf(records, QStringLiteral("20260002"));
    QVERIFY(yellow);
    QVERIFY(yellow->level == WarningLevel::Yellow);
    QCOMPARE(yellow->failedCount, 1);
    QVERIFY(qAbs(yellow->average - (560.0 / 9.0)) < 1e-9);
    QVERIFY(yellow->reason.contains(QStringLiteral("不及格 1 门")));
    QVERIFY(yellow->reason.contains(QStringLiteral("C++程序设计(50)")));
    QVERIFY(yellow->reason.contains(QStringLiteral("加权平均 62.2222")));

    const WarningRecord *red = recordOf(records, QStringLiteral("20260003"));
    QVERIFY(red);
    QVERIFY(red->level == WarningLevel::Red);
    QCOMPARE(red->failedCount, 3);
    QVERIFY(qAbs(red->average - (380.0 / 9.0)) < 1e-9);
    QVERIFY(red->reason.contains(QStringLiteral("不及格 3 门（达到预警线 2 门）")));
    QVERIFY(red->reason.contains(QStringLiteral("C++程序设计(50)")));
    QVERIFY(red->reason.contains(QStringLiteral("高等数学(40)")));
    QVERIFY(red->reason.contains(QStringLiteral("大学英语(30)")));
    QVERIFY(red->reason.contains(QStringLiteral("加权平均 42.2222")));
    QVERIFY(red->reason.contains(QStringLiteral("低于预警线 60")));

    const WarningRecord *noScore = recordOf(records, QStringLiteral("20260004"));
    QVERIFY(noScore);
    QCOMPARE(noScore->average, -1.0);
    QCOMPARE(noScore->failedCount, 0);
    QVERIFY(noScore->level == WarningLevel::None);
    QVERIFY(noScore->reason.isEmpty());

    const WarningRecord *averageRed = recordOf(records, QStringLiteral("20260005"));
    QVERIFY(averageRed);
    QVERIFY(averageRed->level == WarningLevel::Red);
    QCOMPARE(averageRed->failedCount, 1);
    QVERIFY(averageRed->reason.contains(QStringLiteral("加权平均 51.1111")));
    QVERIFY(averageRed->reason.contains(QStringLiteral("低于预警线 60")));
}

void WarningTests::emptyStates()
{
    DataStore store;
    WarningPage page(&store, counselorSession());

    auto *stack = page.findChild<QStackedWidget *>(
        QStringLiteral("warningContentStack"));
    auto *table = page.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    auto *emptyLabel = page.findChild<QLabel *>(
        QStringLiteral("warningEmptyLabel"));
    auto *summaryLabel = page.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    QVERIFY(stack);
    QVERIFY(table);
    QVERIFY(emptyLabel);
    QVERIFY(summaryLabel);

    QCOMPARE(stack->currentIndex(), 1);
    QCOMPARE(table->rowCount(), 0);
    QVERIFY(emptyLabel->text().contains(QStringLiteral("暂无学生数据")));

    Student student = makeStudent(QStringLiteral("20260010"),
                                  QStringLiteral("空成绩"));
    QVERIFY(store.addStudent(student));
    QVERIFY(emptyLabel->text().contains(QStringLiteral("暂无成绩数据")));
    QCOMPARE(stack->currentIndex(), 1);

    QVERIFY(store.addCourse(makeCourse(QStringLiteral("C010"),
                                       QStringLiteral("测试课程"), 2.0)));
    QVERIFY(addScore(store, QStringLiteral("20260010"),
                     QStringLiteral("C010"), 80.0));
    QVERIFY(emptyLabel->text().contains(QStringLiteral("均未达到预警条件")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("正常 1 人")));
    QCOMPARE(stack->currentIndex(), 1);
    QCOMPARE(table->rowCount(), 0);
}

void WarningTests::tableContent()
{
    DataStore store;
    QVERIFY(seedScenario(store));

    WarningPage page(&store, counselorSession());
    auto *table = page.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    auto *summaryLabel = page.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    auto *stack = page.findChild<QStackedWidget *>(
        QStringLiteral("warningContentStack"));
    QVERIFY(table);
    QVERIFY(summaryLabel);
    QVERIFY(stack);

    QCOMPARE(table->columnCount(), 6);
    QCOMPARE(table->rowCount(), 3);
    QCOMPARE(stack->currentIndex(), 0);

    QHeaderView *header = table->horizontalHeader();
    QVERIFY(header->stretchLastSection());
    for (int column = 0; column < table->columnCount(); ++column) {
        QCOMPARE(header->sectionResizeMode(column), QHeaderView::Interactive);
    }

    QVERIFY(table->item(0, 0));
    QVERIFY(table->item(1, 0));
    QVERIFY(table->item(2, 0));
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("20260003"));
    QCOMPARE(table->item(1, 0)->text(), QStringLiteral("20260005"));
    QCOMPARE(table->item(2, 0)->text(), QStringLiteral("20260002"));
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("42.2222"));
    QCOMPARE(table->item(1, 2)->text(), QStringLiteral("51.1111"));
    QCOMPARE(table->item(2, 2)->text(), QStringLiteral("62.2222"));

    QVERIFY(rowForStudent(table, QStringLiteral("20260001")) < 0);
    QVERIFY(rowForStudent(table, QStringLiteral("20260004")) < 0);

    for (int row = 0; row < table->rowCount(); ++row) {
        for (int column = 0; column < table->columnCount(); ++column) {
            QTableWidgetItem *item = table->item(row, column);
            QVERIFY(item);
            QVERIFY(!(item->flags() & Qt::ItemIsEditable));
        }
        QVERIFY(table->item(row, 5)->text().size() > 10);
    }

    const int redRow = rowForStudent(table, QStringLiteral("20260003"));
    QVERIFY(redRow >= 0);
    QCOMPARE(table->item(redRow, 4)->text(), QStringLiteral("红色预警"));
    QVERIFY(table->item(redRow, 5)->text().contains(QStringLiteral("不及格 3 门")));
    QVERIFY(table->item(redRow, 5)->text().contains(QStringLiteral("高等数学(40)")));

    const int yellowRow = rowForStudent(table, QStringLiteral("20260002"));
    QVERIFY(yellowRow >= 0);
    QCOMPARE(table->item(yellowRow, 4)->text(), QStringLiteral("黄色预警"));
    QVERIFY(table->item(yellowRow, 5)->text().contains(
        QStringLiteral("加权平均 62.2222")));

    QVERIFY(summaryLabel->text().contains(QStringLiteral("红色预警 2 人")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("黄色预警 1 人")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("正常 2 人")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("暂无成绩")));
}

void WarningTests::ruleChangeRecomputes()
{
    DataStore store;
    QVERIFY(seedScenario(store));

    WarningPage page(&store, counselorSession());
    auto *table = page.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    auto *summaryLabel = page.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    auto *passSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("passLineSpin"));
    auto *averageSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("averageLineSpin"));
    auto *failCountSpin = page.findChild<QSpinBox *>(
        QStringLiteral("failCountLineSpin"));
    auto *applyButton = page.findChild<QPushButton *>(
        QStringLiteral("applyRuleButton"));
    QVERIFY(table);
    QVERIFY(summaryLabel);
    QVERIFY(passSpin);
    QVERIFY(averageSpin);
    QVERIFY(failCountSpin);
    QVERIFY(applyButton);

    QCOMPARE(passSpin->value(), 60.0);
    QCOMPARE(averageSpin->value(), 60.0);
    QCOMPARE(failCountSpin->value(), 2);
    QCOMPARE(table->rowCount(), 3);

    // 不及格门数预警线改为 1：李四从黄色升级为红色。
    failCountSpin->setValue(1);
    applyButton->click();
    QCOMPARE(store.warningRule().failCountLine, 1);
    QCOMPARE(table->rowCount(), 3);
    const int liSiRow = rowForStudent(table, QStringLiteral("20260002"));
    QVERIFY(liSiRow >= 0);
    QCOMPARE(table->item(liSiRow, 4)->text(), QStringLiteral("红色预警"));
    QVERIFY(table->item(liSiRow, 5)->text().contains(
        QStringLiteral("达到预警线 1 门")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("红色预警 3 人")));

    // 及格线降到 45、平均分线升到 80：张三因平均分进入红色名单，
    // 李四不再有不及格课程，也因平均分红色；无成绩的赵六仍不出现。
    passSpin->setValue(45.0);
    averageSpin->setValue(80.0);
    failCountSpin->setValue(2);
    applyButton->click();
    QCOMPARE(store.warningRule().passLine, 45.0);
    QCOMPARE(store.warningRule().averageLine, 80.0);
    QCOMPARE(store.warningRule().failCountLine, 2);
    QCOMPARE(table->rowCount(), 4);

    const int zhangSanRow = rowForStudent(table, QStringLiteral("20260001"));
    QVERIFY(zhangSanRow >= 0);
    QCOMPARE(table->item(zhangSanRow, 4)->text(), QStringLiteral("红色预警"));
    QCOMPARE(table->item(zhangSanRow, 3)->text(), QStringLiteral("0"));
    QVERIFY(table->item(zhangSanRow, 5)->text().contains(
        QStringLiteral("无不及格课程")));
    QVERIFY(table->item(zhangSanRow, 5)->text().contains(
        QStringLiteral("加权平均 72.2222")));
    QVERIFY(table->item(zhangSanRow, 5)->text().contains(
        QStringLiteral("低于预警线 80")));

    const int liSiRowAfter = rowForStudent(table, QStringLiteral("20260002"));
    QVERIFY(liSiRowAfter >= 0);
    QCOMPARE(table->item(liSiRowAfter, 3)->text(), QStringLiteral("0"));
    QVERIFY(table->item(liSiRowAfter, 5)->text().contains(
        QStringLiteral("无不及格课程")));
    QVERIFY(table->item(liSiRowAfter, 5)->text().contains(
        QStringLiteral("加权平均 62.2222")));

    QVERIFY(rowForStudent(table, QStringLiteral("20260004")) < 0);
    QVERIFY(summaryLabel->text().contains(QStringLiteral("黄色预警 0 人")));
    QVERIFY(summaryLabel->text().contains(QStringLiteral("正常 1 人")));

    // 预警页不能修改学生、课程、成绩。
    QCOMPARE(static_cast<int>(store.students().size()), 5);
    QCOMPARE(static_cast<int>(store.courses().size()), 3);
    QCOMPARE(static_cast<int>(store.scores().size()), 12);
}

void WarningTests::ruleFailureShowsError()
{
    DataStore store;
    QVERIFY(seedScenario(store));

    WarningPage page(&store, counselorSession());
    auto *passSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("passLineSpin"));
    auto *applyButton = page.findChild<QPushButton *>(
        QStringLiteral("applyRuleButton"));
    QVERIFY(passSpin);
    QVERIFY(applyButton);

    // 临时突破界面的合法范围，让 DataStore 返回失败，验证错误信息被显示。
    passSpin->setMaximum(150.0);
    passSpin->setValue(120.0);

    QString shownText;
    QTimer::singleShot(0, [&shownText]() {
        auto *box = qobject_cast<QMessageBox *>(
            QApplication::activeModalWidget());
        if (box) {
            shownText = box->text();
            box->accept();
        }
    });
    applyButton->click();

    QCOMPARE(store.warningRule().passLine, 60.0);
    QVERIFY(shownText.contains(
        QStringLiteral("单科及格线必须在 0–100 之间")));
}

void WarningTests::rulePersistence()
{
    QTemporaryDir tempDir(QDir(QCoreApplication::applicationDirPath())
                              .filePath(QStringLiteral("warning_test_XXXXXX")));
    QVERIFY(tempDir.isValid());
    const QString path = tempDir.filePath(QStringLiteral("warning_data.json"));

    DataStore store;
    QVERIFY(seedScenario(store));
    WarningPage page(&store, counselorSession());

    auto *passSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("passLineSpin"));
    auto *averageSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("averageLineSpin"));
    auto *failCountSpin = page.findChild<QSpinBox *>(
        QStringLiteral("failCountLineSpin"));
    auto *applyButton = page.findChild<QPushButton *>(
        QStringLiteral("applyRuleButton"));
    QVERIFY(passSpin);
    QVERIFY(averageSpin);
    QVERIFY(failCountSpin);
    QVERIFY(applyButton);

    passSpin->setValue(55.0);
    averageSpin->setValue(70.0);
    failCountSpin->setValue(3);
    applyButton->click();

    QCOMPARE(store.warningRule().passLine, 55.0);
    QCOMPARE(store.warningRule().averageLine, 70.0);
    QCOMPARE(store.warningRule().failCountLine, 3);
    QString error;
    QVERIFY2(store.save(path, &error), qPrintable(error));

    DataStore reopened;
    QVERIFY2(reopened.load(path, &error), qPrintable(error));
    QCOMPARE(reopened.warningRule().passLine, 55.0);
    QCOMPARE(reopened.warningRule().averageLine, 70.0);
    QCOMPARE(reopened.warningRule().failCountLine, 3);

    WarningPage reopenedPage(&reopened, counselorSession());
    auto *passSpin2 = reopenedPage.findChild<QDoubleSpinBox *>(
        QStringLiteral("passLineSpin"));
    auto *averageSpin2 = reopenedPage.findChild<QDoubleSpinBox *>(
        QStringLiteral("averageLineSpin"));
    auto *failCountSpin2 = reopenedPage.findChild<QSpinBox *>(
        QStringLiteral("failCountLineSpin"));
    auto *table2 = reopenedPage.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    auto *summary2 = reopenedPage.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    QVERIFY(passSpin2);
    QVERIFY(averageSpin2);
    QVERIFY(failCountSpin2);
    QVERIFY(table2);
    QVERIFY(summary2);
    QCOMPARE(passSpin2->value(), 55.0);
    QCOMPARE(averageSpin2->value(), 70.0);
    QCOMPARE(failCountSpin2->value(), 3);
    QCOMPARE(table2->rowCount(), 3);
    QVERIFY(summary2->text().contains(QStringLiteral("红色预警 3 人")));

    const int row = rowForStudent(table2, QStringLiteral("20260002"));
    QVERIFY(row >= 0);
    QCOMPARE(table2->item(row, 4)->text(), QStringLiteral("红色预警"));
    QVERIFY(table2->item(row, 5)->text().contains(
        QStringLiteral("加权平均 62.2222")));
    QVERIFY(table2->item(row, 5)->text().contains(
        QStringLiteral("低于预警线 70")));
}

void WarningTests::autoRefreshOnScoreAndStudentChanges()
{
    DataStore store;
    QVERIFY(store.addCourse(makeCourse(QStringLiteral("C101"),
                                       QStringLiteral("程序设计"), 4.0)));
    QVERIFY(store.addCourse(makeCourse(QStringLiteral("C102"),
                                       QStringLiteral("数学"), 3.0)));
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("S101"),
                                         QStringLiteral("测试学生"))));
    QVERIFY(addScore(store, QStringLiteral("S101"),
                     QStringLiteral("C101"), 80.0));
    QVERIFY(addScore(store, QStringLiteral("S101"),
                     QStringLiteral("C102"), 70.0));

    WarningPage page(&store, counselorSession());
    auto *table = page.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    auto *stack = page.findChild<QStackedWidget *>(
        QStringLiteral("warningContentStack"));
    auto *summary = page.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    auto *refreshButton = page.findChild<QPushButton *>(
        QStringLiteral("refreshButton"));
    QVERIFY(table);
    QVERIFY(stack);
    QVERIFY(summary);
    QVERIFY(refreshButton);
    QCOMPARE(table->rowCount(), 0);
    QCOMPARE(stack->currentIndex(), 1);

    // 成绩变化：不手动调用 refresh，页面应自动出现预警。
    QVERIFY(addScore(store, QStringLiteral("S101"),
                     QStringLiteral("C101"), 40.0));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(stack->currentIndex(), 0);
    const int row = rowForStudent(table, QStringLiteral("S101"));
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 4)->text(), QStringLiteral("红色预警"));
    QVERIFY(table->item(row, 5)->text().contains(
        QStringLiteral("程序设计(40)")));

    // 学生信息变化：姓名应自动刷新。
    Student updated = *store.findStudent(QStringLiteral("S101"));
    updated.name = QStringLiteral("改名后");
    QVERIFY(store.updateStudent(updated));
    QCOMPARE(table->item(row, 1)->text(), QStringLiteral("改名后"));

    // 新增无成绩学生：不能误报，但汇总里的正常人数要增加。
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("S102"),
                                         QStringLiteral("无成绩"))));
    QCOMPARE(table->rowCount(), 1);
    QVERIFY(summary->text().contains(QStringLiteral("暂无成绩")));

    // “重新计算”按钮可重复调用。
    refreshButton->click();
    QCOMPARE(table->rowCount(), 1);
}

void WarningTests::autoRefreshOnCourseChange()
{
    DataStore store;
    Course course;
    course.id = QStringLiteral("C201");
    course.name = QStringLiteral("权重测试");
    course.credit = 2.0;
    course.usualWeight = 100.0;
    course.labWeight = 0.0;
    course.midtermWeight = 0.0;
    course.finalWeight = 0.0;
    QVERIFY(store.addCourse(course));
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("S201"),
                                         QStringLiteral("课程变更"))));

    ScoreRecord score;
    score.studentId = QStringLiteral("S201");
    score.courseId = QStringLiteral("C201");
    score.usual = 90.0;
    score.lab = 0.0;
    score.midterm = 0.0;
    score.finalExam = 0.0;
    QVERIFY(store.setScore(score));

    WarningPage page(&store, counselorSession());
    auto *table = page.findChild<QTableWidget *>(
        QStringLiteral("warningTable"));
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 0);

    // 修改课程权重：总评从 90 变成 0，页面自动重新计算并预警。
    Course changed = *store.findCourse(QStringLiteral("C201"));
    changed.usualWeight = 0.0;
    changed.labWeight = 0.0;
    changed.midtermWeight = 0.0;
    changed.finalWeight = 100.0;
    QVERIFY(store.updateCourse(changed));
    QCOMPARE(table->rowCount(), 1);
    const int row = rowForStudent(table, QStringLiteral("S201"));
    QVERIFY(row >= 0);
    QVERIFY(table->item(row, 5)->text().contains(
        QStringLiteral("权重测试(0)")));

    // 修改课程名：原因文字中的课程名一起刷新。
    changed = *store.findCourse(QStringLiteral("C201"));
    changed.name = QStringLiteral("权重测试改名");
    QVERIFY(store.updateCourse(changed));
    QVERIFY(table->item(row, 5)->text().contains(
        QStringLiteral("权重测试改名(0)")));
}

void WarningTests::pendingRuleEditsSurviveDataChange()
{
    DataStore store;
    QVERIFY(seedScenario(store));

    WarningPage page(&store, counselorSession());
    auto *passSpin = page.findChild<QDoubleSpinBox *>(
        QStringLiteral("passLineSpin"));
    auto *applyButton = page.findChild<QPushButton *>(
        QStringLiteral("applyRuleButton"));
    QVERIFY(passSpin);
    QVERIFY(applyButton);

    passSpin->setValue(70.0);
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("20260006"),
                                         QStringLiteral("待定学生"))));
    // 还没应用的新阈值不应被数据变化刷新覆盖。
    QCOMPARE(passSpin->value(), 70.0);
    QCOMPARE(store.warningRule().passLine, 60.0);

    applyButton->click();
    QCOMPARE(store.warningRule().passLine, 70.0);
}

void WarningTests::nullStoreIsSafe()
{
    WarningPage page(nullptr, counselorSession());
    page.refresh();

    auto *summary = page.findChild<QLabel *>(
        QStringLiteral("warningSummaryLabel"));
    auto *stack = page.findChild<QStackedWidget *>(
        QStringLiteral("warningContentStack"));
    auto *applyButton = page.findChild<QPushButton *>(
        QStringLiteral("applyRuleButton"));
    QVERIFY(summary);
    QVERIFY(stack);
    QVERIFY(applyButton);
    QVERIFY(summary->text().contains(QStringLiteral("数据服务不可用")));
    QCOMPARE(stack->currentIndex(), 1);
    QVERIFY(!applyButton->isEnabled());
}

QTEST_MAIN(WarningTests)

#include "warning_tests.moc"
