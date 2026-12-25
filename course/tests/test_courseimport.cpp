#include "../coursepage.h"
#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <xlsxdocument.h>

#include <QAbstractButton>
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include <functional>

namespace {

const QString kExpectedHeader = QStringLiteral(
    "课程号 | 课程名 | 学分 | 平时权重 | 实验权重 | 期中权重 | 期末权重");

UserSession makeSession(UserRole role)
{
    UserSession session;
    session.role = role;
    session.displayName = Permissions::roleName(role);
    return session;
}

QMessageBox *visibleMessageBox()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *box = qobject_cast<QMessageBox *>(widget);
        if (box && box->isVisible()) {
            return box;
        }
    }
    return nullptr;
}

QAbstractButton *findBoxButton(QMessageBox *box, const QString &text)
{
    for (QAbstractButton *button : box->buttons()) {
        if (button->text() == text) {
            return button;
        }
    }
    return nullptr;
}

struct BoxPlanResult
{
    QStringList texts;
    bool unexpectedBox = false;
    bool missingButton = false;
};

// 在 trigger() 引起的模态循环中，按顺序点击指定文字的按钮并记录提示内容。
// 未列入计划的提示框会被自动关闭并标记 unexpectedBox，避免测试卡死。
BoxPlanResult runWithMessageBoxes(const QStringList &buttonTexts,
                                  const std::function<void()> &trigger)
{
    BoxPlanResult result;
    QTimer timer;
    int index = 0;
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        QMessageBox *box = visibleMessageBox();
        if (!box) {
            return;
        }
        result.texts.append(box->text());

        QAbstractButton *target = nullptr;
        if (index < buttonTexts.size()) {
            target = findBoxButton(box, buttonTexts.at(index));
            ++index;
            if (!target) {
                result.missingButton = true;
            }
        } else {
            result.unexpectedBox = true;
        }

        if (!target) {
            target = box->buttons().isEmpty() ? nullptr : box->buttons().first();
        }
        if (target) {
            target->click();
        } else {
            box->accept();
        }
    });
    timer.start(10);
    trigger();
    timer.stop();
    return result;
}

// 重写文件选择接缝，自动测试时用固定路径驱动按钮点击流程，不打开系统文件对话框。
class FakeCoursePage : public CoursePage
{
public:
    FakeCoursePage(DataStore *store, const UserSession &session)
        : CoursePage(store, session)
    {
    }

    QString nextFilePath;
    int chooserCalls = 0;

protected:
    QString chooseImportExcelFile() override
    {
        ++chooserCalls;
        return nextFilePath;
    }
};

Course makeCourse(const QString &id,
                  const QString &name,
                  double credit,
                  double usual,
                  double lab,
                  double midterm,
                  double finalWeight)
{
    Course course;
    course.id = id;
    course.name = name;
    course.credit = credit;
    course.usualWeight = usual;
    course.labWeight = lab;
    course.midtermWeight = midterm;
    course.finalWeight = finalWeight;
    return course;
}

QList<QVariant> headerRow()
{
    return QList<QVariant>{
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("学分"),
        QStringLiteral("平时权重"),
        QStringLiteral("实验权重"),
        QStringLiteral("期中权重"),
        QStringLiteral("期末权重"),
    };
}

QList<QVariant> courseRow(const QString &id,
                          const QString &name,
                          const QVariant &credit,
                          const QVariant &usual,
                          const QVariant &lab,
                          const QVariant &midterm,
                          const QVariant &finalWeight)
{
    return QList<QVariant>{id, name, credit, usual, lab, midterm, finalWeight};
}

QList<QList<QVariant>> makeRows(const QList<QVariant> &header,
                                const QList<QList<QVariant>> &data)
{
    QList<QList<QVariant>> rows;
    rows.append(header);
    rows.append(data);
    return rows;
}

QList<QList<QVariant>> rowsWithHeader(const QList<QList<QVariant>> &data)
{
    return makeRows(headerRow(), data);
}

QTableWidget *tableOf(QWidget *page)
{
    return page->findChild<QTableWidget *>("courseTable");
}

int rowOfCourse(const QTableWidget *table, const QString &id)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, 1);
        if (item && item->text() == id) {
            return row;
        }
    }
    return -1;
}

struct ImportCallResult
{
    bool ok = false;
    BoxPlanResult boxes;
};

ImportCallResult importViaMethod(CoursePage &page, const QString &path)
{
    ImportCallResult result;
    result.boxes = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { result.ok = page.importCoursesFromFile(path); });
    return result;
}

} // namespace

class CourseImportTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void formatHintAndPermissions();
    void importAddsNewCourses();
    void importUpdatesExistingAndRecalculatesTotal();
    void duplicateCourseIdInFileIsRejected();
    void headerErrors();
    void emptyAndBlankRows();
    void missingFields();
    void nonNumericValues();
    void invalidCreditAndWeights();
    void atomicFailureLeavesDataUnchanged();
    void allowedRolesCanImportAndStudentCannot();
    void fileDialogCancelLeavesDataUnchanged();

private:
    QString uniqueName(const QString &base)
    {
        return QStringLiteral("%1_%2.xlsx").arg(base).arg(++m_fileCounter);
    }

    QString writeWorkbook(const QString &name,
                          const QList<QList<QVariant>> &rows,
                          bool addSecondSheetWithJunk = false);

    QTemporaryDir m_dir;
    int m_fileCounter = 0;
};

QString CourseImportTest::writeWorkbook(const QString &name,
                                        const QList<QList<QVariant>> &rows,
                                        bool addSecondSheetWithJunk)
{
    const QString path = m_dir.filePath(name);
    QXlsx::Document document;
    document.addSheet(QStringLiteral("课程表"));
    for (int r = 0; r < rows.size(); ++r) {
        const QList<QVariant> &row = rows.at(r);
        for (int c = 0; c < row.size(); ++c) {
            document.write(r + 1, c + 1, row.at(c));
        }
    }
    if (addSecondSheetWithJunk) {
        // 第二张工作表故意写入不合法内容，验证导入只读第一张工作表。
        document.addSheet(QStringLiteral("说明"));
        document.write(1, 1, QStringLiteral("这不是课程表"));
        document.write(2, 1, QStringLiteral("应读取第一张工作表"));
    }
    if (!document.saveAs(path)) {
        qWarning() << "saveAs failed:" << path;
    }
    return path;
}

void CourseImportTest::initTestCase()
{
    QVERIFY2(m_dir.isValid(), qPrintable(m_dir.errorString()));
}

void CourseImportTest::formatHintAndPermissions()
{
    DataStore store;
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);

    auto *button = page.findChild<QPushButton *>("importCoursesButton");
    auto *table = tableOf(&page);
    QVERIFY(button && table);
    QCOMPARE(button->text(), QStringLiteral("导入"));
    QVERIFY(button->isVisible());
    QVERIFY(button->isEnabled());
    // 格式提示不再常驻页面，而是在点击“导入”后出现的窗口顶部显示。
    QVERIFY(page.findChild<QLabel *>("importFormatHintLabel") == nullptr);

    // 学生角色不能进入课程管理页；即使构造了页面，导入按钮也不显示、不可用。
    UserSession student = makeSession(UserRole::Student);
    student.userId = QStringLiteral("S001");
    student.displayName = QStringLiteral("张三");
    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Courses));

    DataStore studentStore;
    studentStore.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0));
    FakeCoursePage studentPage(&studentStore, student);
    studentPage.resize(900, 700);
    studentPage.show();
    QTest::qWait(20);

    auto *studentButton =
        studentPage.findChild<QPushButton *>("importCoursesButton");
    QVERIFY(studentButton);
    QVERIFY(studentButton->isHidden());
    QVERIFY(!studentButton->isVisible());
    QVERIFY(!studentButton->isEnabled());
    QVERIFY(studentPage.findChild<QLabel *>("importFormatHintLabel") == nullptr);

    const QString path = writeWorkbook(
        uniqueName("permission_probe"),
        rowsWithHeader({courseRow(QStringLiteral("C900"),
                                  QStringLiteral("不应导入的课程"),
                                  2.0, 20.0, 20.0, 20.0, 40.0)}));
    studentPage.nextFilePath = path;

    bool invoked = false;
    const BoxPlanResult slotResult = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() {
            invoked = QMetaObject::invokeMethod(
                &studentPage, "importCoursesFromExcel", Qt::DirectConnection);
        });
    QVERIFY(invoked);
    QCOMPARE(studentPage.chooserCalls, 0);
    QVERIFY(slotResult.texts.isEmpty());
    QVERIFY(!studentStore.findCourse(QStringLiteral("C900")));

    bool imported = true;
    const BoxPlanResult methodResult = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { imported = studentPage.importCoursesFromFile(path); });
    QVERIFY(!imported);
    QVERIFY(methodResult.texts.isEmpty());
    QVERIFY(!studentStore.findCourse(QStringLiteral("C900")));
    QCOMPARE(int(studentStore.courses().size()), 1);
}

void CourseImportTest::importAddsNewCourses()
{
    DataStore store;
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);

    auto *button = page.findChild<QPushButton *>("importCoursesButton");
    auto *table = tableOf(&page);
    QVERIFY(button && table);

    // 表头与单元格首尾空白允许忽略；第二张工作表应被忽略。
    QList<QVariant> header = headerRow();
    for (int i = 0; i < header.size(); ++i) {
        header[i] = QStringLiteral(" ") + header.at(i).toString()
            + QStringLiteral(" ");
    }
    QList<QList<QVariant>> rows = makeRows(
        header,
        QList<QList<QVariant>>{
            courseRow(QStringLiteral(" C101 "), QStringLiteral(" 数据结构 "),
                       3.5, 10.0, 20.0, 30.0, 40.0),
            courseRow(QStringLiteral("C102"), QStringLiteral("操作系统"),
                       4.0, 20.0, 20.0, 20.0, 40.0),
        });
    const QString path = writeWorkbook(uniqueName("add_new"), rows, true);
    QVERIFY(QFileInfo::exists(path));

    QSignalSpy spy(&store, &DataStore::changed);
    page.nextFilePath = path;
    const BoxPlanResult result = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { button->click(); });

    QCOMPARE(page.chooserCalls, 1);
    QCOMPARE(int(result.texts.size()), 1);
    QVERIFY2(result.texts.first().contains(QStringLiteral("新增 2 条、更新 0 条")),
             qPrintable(result.texts.first()));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(int(store.courses().size()), 2);

    const Course *first = store.findCourse(QStringLiteral("C101"));
    QVERIFY(first);
    QCOMPARE(first->name, QStringLiteral("数据结构"));
    QCOMPARE(first->credit, 3.5);
    QCOMPARE(first->usualWeight, 10.0);
    QCOMPARE(first->labWeight, 20.0);
    QCOMPARE(first->midtermWeight, 30.0);
    QCOMPARE(first->finalWeight, 40.0);

    const Course *second = store.findCourse(QStringLiteral("C102"));
    QVERIFY(second);
    QCOMPARE(second->name, QStringLiteral("操作系统"));
    QCOMPARE(second->credit, 4.0);
    QVERIFY(!store.findCourse(QStringLiteral("这不是课程表")));

    // DataStore::changed 触发页面自动刷新。
    QCOMPARE(table->rowCount(), 2);
    const int row = rowOfCourse(table, QStringLiteral("C101"));
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 2)->text(), QStringLiteral("数据结构"));
    QCOMPARE(table->item(row, 3)->text(), QStringLiteral("3.5"));
    QCOMPARE(table->item(row, 4)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(row, 5)->text(), QStringLiteral("20"));
    QCOMPARE(table->item(row, 6)->text(), QStringLiteral("30"));
    QCOMPARE(table->item(row, 7)->text(), QStringLiteral("40"));
}

void CourseImportTest::importUpdatesExistingAndRecalculatesTotal()
{
    DataStore store;
    Student student;
    student.id = QStringLiteral("S001");
    student.name = QStringLiteral("张三");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    QVERIFY(store.addStudent(student));
    QVERIFY(store.addCourse(
        makeCourse("C001", "C++程序设计", 4.0, 20.0, 20.0, 20.0, 40.0)));

    ScoreRecord score;
    score.studentId = QStringLiteral("S001");
    score.courseId = QStringLiteral("C001");
    score.usual = 100.0;
    score.lab = 0.0;
    score.midterm = 0.0;
    score.finalExam = 0.0;
    QVERIFY(store.setScore(score));
    const ScoreRecord *before =
        store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));
    QVERIFY(before);
    QVERIFY(qFuzzyCompare(store.totalScore(*before), 20.0));

    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *table = tableOf(&page);
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 1);

    const QString path = writeWorkbook(
        uniqueName("update"),
        rowsWithHeader({
            courseRow(QStringLiteral("C001"), QStringLiteral("C++程序设计（进阶）"),
                       4.5, 40.0, 10.0, 20.0, 30.0),
            courseRow(QStringLiteral("C002"), QStringLiteral("大学物理"),
                       3.0, 30.0, 10.0, 20.0, 40.0),
        }));

    const ImportCallResult result = importViaMethod(page, path);
    QVERIFY(result.ok);
    QCOMPARE(int(result.boxes.texts.size()), 1);
    QVERIFY2(result.boxes.texts.first().contains(
                 QStringLiteral("新增 1 条、更新 1 条")),
             qPrintable(result.boxes.texts.first()));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(int(store.courses().size()), 2);

    const Course *updated = store.findCourse(QStringLiteral("C001"));
    QVERIFY(updated);
    QCOMPARE(updated->name, QStringLiteral("C++程序设计（进阶）"));
    QCOMPARE(updated->credit, 4.5);
    QCOMPARE(updated->usualWeight, 40.0);
    QCOMPARE(updated->labWeight, 10.0);
    QCOMPARE(updated->midtermWeight, 20.0);
    QCOMPARE(updated->finalWeight, 30.0);
    QVERIFY(store.findCourse(QStringLiteral("C002")));

    // 已有成绩记录仍在，总评由 DataStore::totalScore() 按新权重重算：100 * 40% = 40。
    const ScoreRecord *after =
        store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));
    QVERIFY(after);
    QCOMPARE(after->usual, 100.0);
    QCOMPARE(after->lab, 0.0);
    QCOMPARE(after->midterm, 0.0);
    QCOMPARE(after->finalExam, 0.0);
    QVERIFY(qFuzzyCompare(store.totalScore(*after), 40.0));

    QCOMPARE(table->rowCount(), 2);
    const int row = rowOfCourse(table, QStringLiteral("C001"));
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, 2)->text(), QStringLiteral("C++程序设计（进阶）"));
    QCOMPARE(table->item(row, 3)->text(), QStringLiteral("4.5"));
    QCOMPARE(table->item(row, 4)->text(), QStringLiteral("40"));
    QCOMPARE(table->item(row, 5)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(row, 6)->text(), QStringLiteral("20"));
    QCOMPARE(table->item(row, 7)->text(), QStringLiteral("30"));
}

void CourseImportTest::duplicateCourseIdInFileIsRejected()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *table = tableOf(&page);
    QVERIFY(table);

    const QString path = writeWorkbook(
        uniqueName("duplicate"),
        rowsWithHeader({
            courseRow(QStringLiteral("C001"), QStringLiteral("被改名的课程"),
                       3.0, 10.0, 20.0, 30.0, 40.0),
            courseRow(QStringLiteral("C002"), QStringLiteral("新课程"),
                       2.0, 20.0, 20.0, 20.0, 40.0),
            courseRow(QStringLiteral("C001"), QStringLiteral("重复课程"),
                       2.0, 20.0, 20.0, 20.0, 40.0),
        }));

    const ImportCallResult result = importViaMethod(page, path);
    QVERIFY(!result.ok);
    QCOMPARE(int(result.boxes.texts.size()), 1);
    const QString text = result.boxes.texts.first();
    QVERIFY2(text.contains(QStringLiteral("第 4 行")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("课程号重复")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("C001")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("首次出现")), qPrintable(text));

    // 整批原子失败：前面的有效更新/新增也不能生效。
    QCOMPARE(int(store.courses().size()), 1);
    const Course *original = store.findCourse(QStringLiteral("C001"));
    QVERIFY(original);
    QCOMPARE(original->name, QStringLiteral("原课程"));
    QCOMPARE(original->credit, 2.0);
    QCOMPARE(original->usualWeight, 20.0);
    QVERIFY(!store.findCourse(QStringLiteral("C002")));
    QCOMPARE(spy.count(), 0);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("原课程"));
}

void CourseImportTest::headerErrors()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *table = tableOf(&page);
    QVERIFY(table);

    const auto expectRejected =
        [&](const QString &baseName,
            const QList<QList<QVariant>> &rows,
            const QString &extraFragment) {
        const QString path = writeWorkbook(uniqueName(baseName), rows);
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY2(!result.ok, qPrintable(baseName));
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("期望表头：") + kExpectedHeader),
                 qPrintable(text));
        if (!extraFragment.isEmpty()) {
            QVERIFY2(text.contains(extraFragment), qPrintable(text));
        }
        QCOMPARE(int(store.courses().size()), 1);
        QCOMPARE(store.findCourse(QStringLiteral("C001"))->name,
                 QStringLiteral("原课程"));
        QVERIFY(!store.findCourse(QStringLiteral("C900")));
        QCOMPARE(spy.count(), 0);
        QCOMPARE(table->rowCount(), 1);
    };

    const QList<QList<QVariant>> validData{
        courseRow(QStringLiteral("C900"), QStringLiteral("新课程"),
                  2.0, 20.0, 20.0, 20.0, 40.0)};

    // 改名。
    {
        QList<QVariant> header = headerRow();
        header[1] = QStringLiteral("课程名称");
        expectRejected(QStringLiteral("header_renamed"),
                       makeRows(header, validData),
                       QStringLiteral("表头错误"));
    }

    // 缺列：表头和数据都只有 6 列。
    {
        QList<QVariant> header = headerRow();
        header.removeLast();
        QList<QVariant> row = validData.first();
        row.removeLast();
        expectRejected(QStringLiteral("header_missing_column"),
                       makeRows(header, QList<QList<QVariant>>{row}),
                       QStringLiteral("缺少列"));
    }

    // 调序：平时权重与实验权重互换。
    {
        QList<QVariant> header = headerRow();
        header.swapItemsAt(3, 4);
        expectRejected(QStringLiteral("header_reordered"),
                       makeRows(header, validData),
                       QStringLiteral("表头错误"));
    }

    // 空表头单元格。
    {
        QList<QVariant> header = headerRow();
        header[2] = QStringLiteral("");
        expectRejected(QStringLiteral("header_blank_cell"),
                       makeRows(header, validData),
                       QStringLiteral("（空）"));
    }

    // 多列：表头多出“备注”。
    {
        QList<QVariant> header = headerRow();
        header.append(QStringLiteral("备注"));
        QList<QVariant> row = validData.first();
        row.append(QStringLiteral("多余"));
        expectRejected(QStringLiteral("header_extra_column"),
                       makeRows(header, QList<QList<QVariant>>{row}),
                       QStringLiteral("多出第 8 列"));
    }

    // 表头正常但数据行多出第 8 列内容。
    {
        QList<QVariant> row = validData.first();
        row.append(QStringLiteral("多余"));
        expectRejected(QStringLiteral("data_extra_column"),
                       rowsWithHeader(QList<QList<QVariant>>{row}),
                       QStringLiteral("第 2 行"));
    }
}

void CourseImportTest::emptyAndBlankRows()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *table = tableOf(&page);
    QVERIFY(table);

    const auto expectUnchanged = [&]() {
        QCOMPARE(int(store.courses().size()), 1);
        QVERIFY(store.findCourse(QStringLiteral("C001")));
        QCOMPARE(store.findCourse(QStringLiteral("C001"))->name,
                 QStringLiteral("原课程"));
        QCOMPARE(spy.count(), 0);
        QCOMPARE(table->rowCount(), 1);
    };

    // 空工作表：有工作表但没有内容。
    {
        const QString path =
            writeWorkbook(uniqueName("empty_sheet"), QList<QList<QVariant>>());
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("期望表头：") + kExpectedHeader),
                 qPrintable(text));
        expectUnchanged();
    }

    // 只有表头，没有数据行。
    {
        const QString path = writeWorkbook(
            uniqueName("header_only"), makeRows(headerRow(), {}));
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("没有数据行")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("期望表头：") + kExpectedHeader),
                 qPrintable(text));
        expectUnchanged();
    }

    // 中间整行空白（第 3 行没有写入任何单元格）。
    {
        QList<QList<QVariant>> data;
        data.append(courseRow(QStringLiteral("C900"), QStringLiteral("先出现的新课程"),
                              2.0, 20.0, 20.0, 20.0, 40.0));
        data.append(QList<QVariant>());
        data.append(courseRow(QStringLiteral("C901"), QStringLiteral("后面的新课程"),
                              2.0, 20.0, 20.0, 20.0, 40.0));
        const QString path =
            writeWorkbook(uniqueName("blank_row"), rowsWithHeader(data));
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("第 3 行")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("空行")), qPrintable(text));
        QVERIFY(!store.findCourse(QStringLiteral("C900")));
        QVERIFY(!store.findCourse(QStringLiteral("C901")));
        expectUnchanged();
    }

    // 整行都是空白文本。
    {
        QList<QList<QVariant>> data;
        data.append(courseRow(QStringLiteral("C900"), QStringLiteral("先出现的新课程"),
                              2.0, 20.0, 20.0, 20.0, 40.0));
        QList<QVariant> whitespaceRow;
        for (int i = 0; i < 7; ++i) {
            whitespaceRow.append(QStringLiteral("   "));
        }
        data.append(whitespaceRow);
        const QString path =
            writeWorkbook(uniqueName("whitespace_row"), rowsWithHeader(data));
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("第 3 行")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("空行")), qPrintable(text));
        expectUnchanged();
    }

    // 0 字节 / 无法读取的 .xlsx 文件。
    {
        const QString badPath = m_dir.filePath(uniqueName("unreadable"));
        QFile file(badPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        const ImportCallResult result = importViaMethod(page, badPath);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("无法读取"))
                     || text.contains(QStringLiteral("期望表头")),
                 qPrintable(text));
        expectUnchanged();
    }

    // 非 .xlsx 后缀不接受。
    {
        const QString csvPath = m_dir.filePath(QStringLiteral("courses.csv"));
        QFile file(csvPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("课程号,课程名,学分,平时权重,实验权重,期中权重,期末权重\n");
        file.close();
        const ImportCallResult result = importViaMethod(page, csvPath);
        QVERIFY(!result.ok);
        QCOMPARE(int(result.boxes.texts.size()), 1);
        QVERIFY2(result.boxes.texts.first().contains(QStringLiteral("只支持 .xlsx")),
                 qPrintable(result.boxes.texts.first()));
        expectUnchanged();
    }
}

void CourseImportTest::missingFields()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);

    const auto expectRowError =
        [&](const QString &baseName,
            const QList<QList<QVariant>> &rows,
            const QString &expectedRow,
            const QString &expectedColumn) {
        const QString path = writeWorkbook(uniqueName(baseName), rows);
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY2(!result.ok, qPrintable(baseName));
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(expectedRow), qPrintable(text));
        QVERIFY2(text.contains(expectedColumn), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("不能为空")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("期望表头：") + kExpectedHeader),
                 qPrintable(text));
        QCOMPARE(int(store.courses().size()), 1);
        QVERIFY(!store.findCourse(QStringLiteral("C900")));
        QVERIFY(!store.findCourse(QStringLiteral("C901")));
        QCOMPARE(spy.count(), 0);
    };

    // 课程号为空。
    expectRowError(QStringLiteral("missing_id"),
                   rowsWithHeader({courseRow(QStringLiteral(""),
                                             QStringLiteral("缺课程号"),
                                             2.0, 20.0, 20.0, 20.0, 40.0)}),
                   QStringLiteral("第 2 行"), QStringLiteral("课程号"));

    // 课程名为纯空白。
    expectRowError(QStringLiteral("missing_name"),
                   rowsWithHeader({courseRow(QStringLiteral("C900"),
                                             QStringLiteral("   "),
                                             2.0, 20.0, 20.0, 20.0, 40.0)}),
                   QStringLiteral("第 2 行"), QStringLiteral("课程名"));

    // 学分为空单元格。
    {
        QList<QVariant> row = courseRow(QStringLiteral("C900"),
                                        QStringLiteral("缺学分"),
                                        2.0, 20.0, 20.0, 20.0, 40.0);
        row[2] = QVariant();
        expectRowError(QStringLiteral("missing_credit"), rowsWithHeader({row}),
                       QStringLiteral("第 2 行"), QStringLiteral("学分"));
    }

    // 期末权重为空单元格。
    {
        QList<QVariant> row = courseRow(QStringLiteral("C900"),
                                        QStringLiteral("缺期末权重"),
                                        2.0, 20.0, 20.0, 20.0, 40.0);
        row[6] = QVariant();
        expectRowError(QStringLiteral("missing_final_weight"),
                       rowsWithHeader({row}),
                       QStringLiteral("第 2 行"), QStringLiteral("期末权重"));
    }

    // 第一行合法、第二行缺字段：错误行号应是 Excel 第 3 行，且第一行也不能入库。
    expectRowError(QStringLiteral("missing_field_later"),
                   rowsWithHeader({
                       courseRow(QStringLiteral("C900"), QStringLiteral("先出现的新课程"),
                                 2.0, 20.0, 20.0, 20.0, 40.0),
                       courseRow(QStringLiteral("C901"), QStringLiteral(""),
                                 2.0, 20.0, 20.0, 20.0, 40.0),
                   }),
                   QStringLiteral("第 3 行"), QStringLiteral("课程名"));
}

void CourseImportTest::nonNumericValues()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);

    const auto expectNumericError = [&](const QString &baseName,
                                        const QList<QVariant> &row,
                                        const QString &expectedColumn) {
        const QString path =
            writeWorkbook(uniqueName(baseName), rowsWithHeader({row}));
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY2(!result.ok, qPrintable(baseName));
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("第 2 行")), qPrintable(text));
        QVERIFY2(text.contains(expectedColumn), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("有效数字")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("期望表头：") + kExpectedHeader),
                 qPrintable(text));
        QCOMPARE(int(store.courses().size()), 1);
        QVERIFY(!store.findCourse(QStringLiteral("C900")));
        QCOMPARE(spy.count(), 0);
    };

    expectNumericError(
        QStringLiteral("non_numeric_credit"),
        courseRow(QStringLiteral("C900"), QStringLiteral("非数学分"),
                  QStringLiteral("abc"), 20.0, 20.0, 20.0, 40.0),
        QStringLiteral("学分"));

    expectNumericError(
        QStringLiteral("non_numeric_percent_weight"),
        courseRow(QStringLiteral("C900"), QStringLiteral("带百分号的权重"),
                  2.0, QStringLiteral("20%"), 20.0, 20.0, 40.0),
        QStringLiteral("平时权重"));

    expectNumericError(
        QStringLiteral("non_numeric_chinese"),
        courseRow(QStringLiteral("C900"), QStringLiteral("中文数词"),
                  2.0, 20.0, 20.0, QStringLiteral("三十"), 40.0),
        QStringLiteral("期中权重"));

    // 布尔值不是数值。
    expectNumericError(
        QStringLiteral("non_numeric_bool"),
        courseRow(QStringLiteral("C900"), QStringLiteral("布尔值"),
                  true, 20.0, 20.0, 20.0, 40.0),
        QStringLiteral("学分"));
}

void CourseImportTest::invalidCreditAndWeights()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);

    const auto expectRangeError = [&](const QString &baseName,
                                      const QList<QVariant> &row,
                                      const QStringList &fragments) {
        const QString path =
            writeWorkbook(uniqueName(baseName), rowsWithHeader({row}));
        const ImportCallResult result = importViaMethod(page, path);
        QVERIFY2(!result.ok, qPrintable(baseName));
        QCOMPARE(int(result.boxes.texts.size()), 1);
        const QString text = result.boxes.texts.first();
        QVERIFY2(text.contains(QStringLiteral("第 2 行")), qPrintable(text));
        for (const QString &fragment : fragments) {
            QVERIFY2(text.contains(fragment),
                     qPrintable(QStringLiteral("%1: %2").arg(baseName, text)));
        }
        QCOMPARE(int(store.courses().size()), 1);
        QVERIFY(!store.findCourse(QStringLiteral("C900")));
        QCOMPARE(spy.count(), 0);
    };

    expectRangeError(
        QStringLiteral("credit_zero"),
        courseRow(QStringLiteral("C900"), QStringLiteral("学分为零"),
                  0.0, 20.0, 20.0, 20.0, 40.0),
        {QStringLiteral("学分"), QStringLiteral("大于 0")});

    expectRangeError(
        QStringLiteral("credit_negative"),
        courseRow(QStringLiteral("C900"), QStringLiteral("学分为负"),
                  -2.5, 20.0, 20.0, 20.0, 40.0),
        {QStringLiteral("学分"), QStringLiteral("大于 0")});

    // 单项权重为负（其余权重正常、合计仍为 100）。
    expectRangeError(
        QStringLiteral("weight_negative"),
        courseRow(QStringLiteral("C900"), QStringLiteral("负权重"),
                  2.0, -5.0, 25.0, 30.0, 50.0),
        {QStringLiteral("平时权重"), QStringLiteral("0–100")});

    // 单项权重超过 100。
    expectRangeError(
        QStringLiteral("weight_over_100"),
        courseRow(QStringLiteral("C900"), QStringLiteral("权重越界"),
                  2.0, 120.0, 0.0, 0.0, 0.0),
        {QStringLiteral("平时权重"), QStringLiteral("0–100")});

    // 权重合计不为 100。
    expectRangeError(
        QStringLiteral("weight_sum_90"),
        courseRow(QStringLiteral("C900"), QStringLiteral("权重合计九十"),
                  2.0, 20.0, 20.0, 20.0, 30.0),
        {QStringLiteral("权重之和必须为 100"), QStringLiteral("当前为 90")});

    // 权重合计大于 100（单项都还在范围内）。
    expectRangeError(
        QStringLiteral("weight_sum_110"),
        courseRow(QStringLiteral("C900"), QStringLiteral("权重合计一百一十"),
                  2.0, 30.0, 30.0, 30.0, 20.0),
        {QStringLiteral("权重之和必须为 100"), QStringLiteral("当前为 110")});
}

void CourseImportTest::atomicFailureLeavesDataUnchanged()
{
    DataStore store;
    Student student;
    student.id = QStringLiteral("S001");
    student.name = QStringLiteral("张三");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    QVERIFY(store.addStudent(student));
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    ScoreRecord score;
    score.studentId = QStringLiteral("S001");
    score.courseId = QStringLiteral("C001");
    score.usual = 100.0;
    score.lab = 0.0;
    score.midterm = 0.0;
    score.finalExam = 0.0;
    QVERIFY(store.setScore(score));

    const Course snapshot = *store.findCourse(QStringLiteral("C001"));
    const ScoreRecord scoreSnapshot =
        *store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));

    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *table = tableOf(&page);
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 1);

    // 前两行都是合法修改/新增，第 4 行学分为 0：整批失败，前面的行也不能生效。
    const QString path = writeWorkbook(
        uniqueName("atomic"),
        rowsWithHeader({
            courseRow(QStringLiteral("C001"), QStringLiteral("被改名的课程"),
                       5.0, 50.0, 10.0, 20.0, 20.0),
            courseRow(QStringLiteral("C002"), QStringLiteral("新课程"),
                       3.0, 20.0, 20.0, 20.0, 40.0),
            courseRow(QStringLiteral("C003"), QStringLiteral("坏课程"),
                       0.0, 20.0, 20.0, 20.0, 40.0),
        }));

    const ImportCallResult result = importViaMethod(page, path);
    QVERIFY(!result.ok);
    QCOMPARE(int(result.boxes.texts.size()), 1);
    const QString text = result.boxes.texts.first();
    QVERIFY2(text.contains(QStringLiteral("第 4 行")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("学分")), qPrintable(text));
    QVERIFY2(text.contains(QStringLiteral("大于 0")), qPrintable(text));
    QCOMPARE(spy.count(), 0);

    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(int(store.scores().size()), 1);
    const Course *current = store.findCourse(QStringLiteral("C001"));
    QVERIFY(current);
    QCOMPARE(current->name, snapshot.name);
    QCOMPARE(current->credit, snapshot.credit);
    QCOMPARE(current->usualWeight, snapshot.usualWeight);
    QCOMPARE(current->labWeight, snapshot.labWeight);
    QCOMPARE(current->midtermWeight, snapshot.midtermWeight);
    QCOMPARE(current->finalWeight, snapshot.finalWeight);
    QVERIFY(!store.findCourse(QStringLiteral("C002")));
    QVERIFY(!store.findCourse(QStringLiteral("C003")));

    const ScoreRecord *currentScore =
        store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));
    QVERIFY(currentScore);
    QCOMPARE(currentScore->usual, scoreSnapshot.usual);
    QVERIFY(qFuzzyCompare(store.totalScore(*currentScore), 20.0));

    // 页面上的表格也保持原样。
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("C001"));
    QCOMPARE(table->item(0, 2)->text(), snapshot.name);
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("2"));
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("20"));
}

void CourseImportTest::allowedRolesCanImportAndStudentCannot()
{
    const QList<UserRole> allowedRoles{
        UserRole::Teacher,
        UserRole::Counselor,
        UserRole::Admin,
    };

    int index = 0;
    for (UserRole role : allowedRoles) {
        ++index;
        DataStore store;
        const UserSession session = makeSession(role);
        QVERIFY(Permissions::canEditCourses(session));
        QVERIFY(Permissions::canViewPage(session, Permissions::Page::Courses));

        FakeCoursePage page(&store, session);
        page.resize(900, 700);
        page.show();
        QTest::qWait(20);

        auto *button = page.findChild<QPushButton *>("importCoursesButton");
        auto *table = tableOf(&page);
        QVERIFY(button && table);
        QVERIFY(button->isVisible());
        QVERIFY(button->isEnabled());
        QVERIFY(page.findChild<QLabel *>("importFormatHintLabel") == nullptr);

        const QString id = QStringLiteral("R%1").arg(index);
        const QString path = writeWorkbook(
            uniqueName(QStringLiteral("role_%1").arg(index)),
            rowsWithHeader({courseRow(id, Permissions::roleName(role)
                                              + QStringLiteral("课程"),
                                      2.0, 20.0, 20.0, 20.0, 40.0)}));

        page.nextFilePath = path;
        const BoxPlanResult result = runWithMessageBoxes(
            QStringList{QStringLiteral("确定")},
            [&]() { button->click(); });

        QCOMPARE(page.chooserCalls, 1);
        QCOMPARE(int(result.texts.size()), 1);
        QVERIFY2(result.texts.first().contains(
                     QStringLiteral("新增 1 条、更新 0 条")),
                 qPrintable(result.texts.first()));
        QVERIFY(store.findCourse(id));
        QCOMPARE(int(store.courses().size()), 1);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 1)->text(), id);
    }

    // 学生：不显示课程管理页，构造出的页面也没有导入入口，处理函数开头再次拦截。
    UserSession student = makeSession(UserRole::Student);
    student.userId = QStringLiteral("S001");
    student.displayName = QStringLiteral("张三");
    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Courses));
    QVERIFY(!Permissions::canEditCourses(student));

    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const QString path = writeWorkbook(
        uniqueName("student_blocked"),
        rowsWithHeader({courseRow(QStringLiteral("C900"),
                                  QStringLiteral("学生不能导入"),
                                  2.0, 20.0, 20.0, 20.0, 40.0)}));

    FakeCoursePage page(&store, student);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *button = page.findChild<QPushButton *>("importCoursesButton");
    QVERIFY(button);
    QVERIFY(button->isHidden());
    QVERIFY(!button->isEnabled());
    QVERIFY(page.findChild<QLabel *>("importFormatHintLabel") == nullptr);
    page.nextFilePath = path;

    bool invoked = false;
    const BoxPlanResult slotResult = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() {
            invoked = QMetaObject::invokeMethod(
                &page, "importCoursesFromExcel", Qt::DirectConnection);
        });
    QVERIFY(invoked);
    QCOMPARE(page.chooserCalls, 0);
    QVERIFY(slotResult.texts.isEmpty());

    bool imported = true;
    const BoxPlanResult methodResult = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { imported = page.importCoursesFromFile(path); });
    QVERIFY(!imported);
    QVERIFY(methodResult.texts.isEmpty());
    QVERIFY(!store.findCourse(QStringLiteral("C900")));
    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(spy.count(), 0);
}

void CourseImportTest::fileDialogCancelLeavesDataUnchanged()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "原课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QSignalSpy spy(&store, &DataStore::changed);
    const UserSession teacher = makeSession(UserRole::Teacher);
    FakeCoursePage page(&store, teacher);
    page.resize(900, 700);
    page.show();
    QTest::qWait(20);
    auto *button = page.findChild<QPushButton *>("importCoursesButton");
    auto *table = tableOf(&page);
    QVERIFY(button && table);

    // 模拟用户在文件对话框中点了取消/关闭（返回空路径）。
    page.nextFilePath = QString();
    const BoxPlanResult result = runWithMessageBoxes(
        QStringList(), [&]() { button->click(); });
    QCOMPARE(page.chooserCalls, 1);
    QVERIFY(result.texts.isEmpty());
    QCOMPARE(spy.count(), 0);
    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(store.findCourse(QStringLiteral("C001"))->name,
             QStringLiteral("原课程"));
    QCOMPARE(table->rowCount(), 1);

    // 正常选择文件时走同一个按钮入口。
    const QString path = writeWorkbook(
        uniqueName("button_success"),
        rowsWithHeader({courseRow(QStringLiteral("C002"), QStringLiteral("按钮导入课程"),
                                  3.0, 20.0, 20.0, 20.0, 40.0)}));
    page.nextFilePath = path;
    const BoxPlanResult second = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { button->click(); });
    QCOMPARE(page.chooserCalls, 2);
    QCOMPARE(int(second.texts.size()), 1);
    QVERIFY2(second.texts.first().contains(QStringLiteral("新增 1 条、更新 0 条")),
             qPrintable(second.texts.first()));
    QVERIFY(store.findCourse(QStringLiteral("C002")));
    QCOMPARE(int(store.courses().size()), 2);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(table->rowCount(), 2);
}

QTEST_MAIN(CourseImportTest)
#include "test_courseimport.moc"
