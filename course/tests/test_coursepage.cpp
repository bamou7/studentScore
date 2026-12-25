#include "../coursepage.h"
#include "datastore.h"
#include "user_session.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRect>
#include <QTableWidget>
#include <QTimer>
#include <QtTest>

#include <functional>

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

constexpr int kTimeoutMs = 5000;

constexpr int kCheckColumn = 0;
constexpr int kIdColumn = 1;
constexpr int kNameColumn = 2;
constexpr int kCreditColumn = 3;
constexpr int kUsualColumn = 4;
constexpr int kLabColumn = 5;
constexpr int kMidtermColumn = 6;
constexpr int kFinalColumn = 7;

bool waitFor(const std::function<bool()> &predicate, int timeoutMs = kTimeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate()) {
        if (timer.elapsed() > timeoutMs) {
            return false;
        }
        QTest::qWait(10);
    }
    return true;
}

QDialog *visibleCourseDialog()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *dialog = qobject_cast<QDialog *>(widget);
        if (dialog && dialog->isVisible()
            && dialog->objectName() == QLatin1String("courseDialog")) {
            return dialog;
        }
    }
    return nullptr;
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

void closeVisibleDialogs()
{
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        auto *dialog = qobject_cast<QDialog *>(widget);
        if (dialog && dialog->isVisible()) {
            dialog->reject();
        }
    }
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

QPushButton *dialogOkButton(QDialog *dialog)
{
    return dialog->findChild<QPushButton *>("courseDialogOkButton");
}

void clickDialogOk(QDialog *dialog)
{
    if (QPushButton *okButton = dialogOkButton(dialog)) {
        okButton->click();
    } else {
        dialog->accept();
    }
}

bool fillDialog(QDialog *dialog,
                const QString &id,
                const QString &name,
                double credit,
                double usual,
                double lab,
                double midterm,
                double finalWeight,
                QString *failure)
{
    auto *idEdit = dialog->findChild<QLineEdit *>("courseIdEdit");
    auto *nameEdit = dialog->findChild<QLineEdit *>("courseNameEdit");
    auto *creditSpin = dialog->findChild<QDoubleSpinBox *>("creditSpin");
    auto *usualSpin = dialog->findChild<QDoubleSpinBox *>("usualWeightSpin");
    auto *labSpin = dialog->findChild<QDoubleSpinBox *>("labWeightSpin");
    auto *midtermSpin = dialog->findChild<QDoubleSpinBox *>("midtermWeightSpin");
    auto *finalSpin = dialog->findChild<QDoubleSpinBox *>("finalWeightSpin");
    if (!idEdit || !nameEdit || !creditSpin || !usualSpin || !labSpin
        || !midtermSpin || !finalSpin) {
        *failure = QStringLiteral("课程弹窗缺少输入控件");
        return false;
    }

    idEdit->setText(id);
    nameEdit->setText(name);
    creditSpin->setValue(credit);
    usualSpin->setValue(usual);
    labSpin->setValue(lab);
    midtermSpin->setValue(midterm);
    finalSpin->setValue(finalWeight);
    return true;
}

// 触发一个会打开课程弹窗的操作，并在弹窗的事件循环中运行 driver。
bool runCourseDialog(const std::function<void()> &trigger,
                     const std::function<void(QDialog *, QString *)> &driver,
                     QString *failure)
{
    failure->clear();
    bool driverRan = false;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, [&]() {
        driverRan = true;
        QDialog *dialog = nullptr;
        if (!waitFor([&]() {
                dialog = visibleCourseDialog();
                return dialog != nullptr;
            })) {
            *failure = QStringLiteral("未找到课程弹窗");
            closeVisibleDialogs();
            return;
        }
        driver(dialog, failure);
        if (dialog->isVisible()) {
            // 保证 trigger() 能返回，避免测试卡住。
            dialog->reject();
        }
    });
    timer.start(0);
    trigger();
    timer.stop();

    if (!driverRan && failure->isEmpty()) {
        *failure = QStringLiteral("操作没有打开课程弹窗");
    }
    return failure->isEmpty();
}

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

QTableWidget *tableOf(QWidget *page)
{
    return page->findChild<QTableWidget *>("courseTable");
}

QPushButton *buttonOf(QWidget *page, const char *name)
{
    return page->findChild<QPushButton *>(QString::fromLatin1(name));
}

int rowOfCourse(const QTableWidget *table, const QString &id)
{
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, kIdColumn);
        if (item && item->text() == id) {
            return row;
        }
    }
    return -1;
}

int selectedRowCount(const QTableWidget *table)
{
    if (!table || !table->selectionModel()) {
        return 0;
    }
    return int(table->selectionModel()->selectedRows().size());
}

bool isRowChecked(const QTableWidget *table, int row)
{
    const QTableWidgetItem *item = table->item(row, kCheckColumn);
    return item && item->checkState() == Qt::Checked;
}

void showPage(CoursePage &page)
{
    page.resize(900, 500);
    page.show();
    QTest::qWait(20);
}

void selectOnlyRow(QTableWidget *table, int row)
{
    table->clearSelection();
    table->selectRow(row);
}

bool clickViewportCell(QTableWidget *table,
                       int row,
                       int column,
                       Qt::KeyboardModifiers modifiers =
                           Qt::KeyboardModifiers())
{
    const QTableWidgetItem *item = table->item(row, column);
    if (!item) {
        return false;
    }
    const QRect rect = table->visualItemRect(item);
    if (!rect.isValid()) {
        return false;
    }
    QTest::mouseClick(table->viewport(), Qt::LeftButton, modifiers,
                      rect.center());
    return true;
}

bool clickCheckCell(QTableWidget *table,
                    int row,
                    Qt::KeyboardModifiers modifiers =
                        Qt::KeyboardModifiers())
{
    return clickViewportCell(table, row, kCheckColumn, modifiers);
}

bool clickCell(QTableWidget *table,
               int row,
               int column,
               Qt::KeyboardModifiers modifiers = Qt::KeyboardModifiers())
{
    return clickViewportCell(table, row, column, modifiers);
}

double spinValue(QDialog *dialog, const char *name)
{
    auto *spin = dialog->findChild<QDoubleSpinBox *>(QString::fromLatin1(name));
    return spin ? spin->value() : -1.0;
}

} // namespace

class CoursePageTest : public QObject
{
    Q_OBJECT

private slots:
    void tableAndSearch();
    void addCourseSuccess();
    void addCourseValidation();
    void addCourseDuplicateId();
    void editCourse();
    void deleteCourses();
    void autoRefreshOnDataChange();
    void multiSelect();
    void batchDeleteCourses();
};

void CoursePageTest::tableAndSearch()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C002", "高等数学", 3.0, 30.0, 0.0, 20.0, 50.0)));
    QVERIFY(store.addCourse(
        makeCourse("C001", "C++程序设计", 4.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C010", "数据结构", 3.5, 10.0, 20.0, 30.0, 40.0)));

    CoursePage page(&store, counselorSession());
    showPage(page);

    auto *table = tableOf(&page);
    auto *search = page.findChild<QLineEdit *>("courseSearchEdit");
    auto *clear = buttonOf(&page, "clearSearchButton");
    QVERIFY(table && search && clear);

    QCOMPARE(table->columnCount(), 8);
    QCOMPARE(table->rowCount(), 3);
    const QStringList expectedHeaders{
        QStringLiteral("选择"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("学分"),
        QStringLiteral("平时权重"),
        QStringLiteral("实验权重"),
        QStringLiteral("期中权重"),
        QStringLiteral("期末权重"),
    };
    for (int column = 0; column < expectedHeaders.size(); ++column) {
        QVERIFY(table->horizontalHeaderItem(column));
        QCOMPARE(table->horizontalHeaderItem(column)->text(),
                 expectedHeaders.at(column));
    }

    // 列宽可手动拖动调整，最后一列自动填满。
    QHeaderView *header = table->horizontalHeader();
    QVERIFY(header->stretchLastSection());
    for (int column = 0; column < table->columnCount(); ++column) {
        QCOMPARE(header->sectionResizeMode(column), QHeaderView::Interactive);
    }

    // 只读、整行选择；默认单选，点击“多选”后才显示复选框并支持多选。
    QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
    QCOMPARE(table->selectionBehavior(), QAbstractItemView::SelectRows);
    QCOMPARE(table->selectionMode(), QAbstractItemView::SingleSelection);
    QVERIFY(table->isColumnHidden(kCheckColumn));
    QVERIFY(!(table->item(0, kIdColumn)->flags() & Qt::ItemIsEditable));
    QVERIFY(table->item(0, kCheckColumn)->flags() & Qt::ItemIsUserCheckable);
    QCOMPARE(table->item(0, kCheckColumn)->checkState(), Qt::Unchecked);

    // 表格按 DataStore 的顺序展示，数值去掉多余的 0。
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C002"));
    QCOMPARE(table->item(0, kNameColumn)->text(), QStringLiteral("高等数学"));
    QCOMPARE(table->item(0, kCreditColumn)->text(), QStringLiteral("3"));
    QCOMPARE(table->item(0, kUsualColumn)->text(), QStringLiteral("30"));
    QCOMPARE(table->item(0, kLabColumn)->text(), QStringLiteral("0"));
    QCOMPARE(table->item(0, kMidtermColumn)->text(), QStringLiteral("20"));
    QCOMPARE(table->item(0, kFinalColumn)->text(), QStringLiteral("50"));

    // 按课程号过滤（不区分大小写）。
    search->setText(QStringLiteral("C001"));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C001"));
    search->setText(QStringLiteral("c001"));
    QCOMPARE(table->rowCount(), 1);

    // 按课程名过滤。
    search->setText(QStringLiteral("数学"));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kNameColumn)->text(), QStringLiteral("高等数学"));

    // 没匹配时为空表，不崩溃。
    search->setText(QStringLiteral("不存在的课程"));
    QCOMPARE(table->rowCount(), 0);

    // 清除搜索。
    clear->click();
    QVERIFY(search->text().isEmpty());
    QCOMPARE(table->rowCount(), 3);

    // 过滤时保留仍然可见的选中行，隐藏后取消选择。
    const int row = rowOfCourse(table, QStringLiteral("C002"));
    QVERIFY(row >= 0);
    selectOnlyRow(table, row);
    QVERIFY(isRowChecked(table, row));
    search->setText(QStringLiteral("数学"));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C002"));
    QVERIFY(isRowChecked(table, 0));
    search->setText(QStringLiteral("C001"));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(selectedRowCount(table), 0);
    clear->click();
    QVERIFY(search->text().isEmpty());
    QCOMPARE(table->rowCount(), 3);
    QCOMPARE(selectedRowCount(table), 0);
}

void CoursePageTest::addCourseSuccess()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "C++程序设计", 4.0, 20.0, 20.0, 20.0, 40.0)));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    auto *addButton = buttonOf(&page, "addCourseButton");
    QVERIFY(table && addButton);
    QCOMPARE(table->rowCount(), 1);

    QString failure;
    const bool ok = runCourseDialog(
        [&]() { addButton->click(); },
        [&](QDialog *dialog, QString *fail) {
            if (!fillDialog(dialog, QStringLiteral("C003"),
                            QStringLiteral("数据结构"), 3.5, 10.0, 20.0,
                            30.0, 40.0, fail)) {
                return;
            }
            const BoxPlanResult result = runWithMessageBoxes(
                QStringList(), [&]() { clickDialogOk(dialog); });
            if (!result.texts.isEmpty()) {
                *fail = QStringLiteral("填写正确却出现提示：%1")
                            .arg(result.texts.join(QStringLiteral(" / ")));
                return;
            }
            if (dialog->isVisible()) {
                *fail = QStringLiteral("填写正确时弹窗没有关闭");
            }
        },
        &failure);
    QVERIFY2(ok, qPrintable(failure));

    QCOMPARE(int(store.courses().size()), 2);
    const Course *added = store.findCourse(QStringLiteral("C003"));
    QVERIFY(added);
    QCOMPARE(added->name, QStringLiteral("数据结构"));
    QCOMPARE(added->credit, 3.5);
    QCOMPARE(added->usualWeight, 10.0);
    QCOMPARE(added->labWeight, 20.0);
    QCOMPARE(added->midtermWeight, 30.0);
    QCOMPARE(added->finalWeight, 40.0);

    // DataStore::changed 触发表格自动刷新。
    QCOMPARE(table->rowCount(), 2);
    const int row = rowOfCourse(table, QStringLiteral("C003"));
    QVERIFY(row >= 0);
    QCOMPARE(table->item(row, kNameColumn)->text(), QStringLiteral("数据结构"));
    QCOMPARE(table->item(row, kCreditColumn)->text(), QStringLiteral("3.5"));
    QCOMPARE(table->item(row, kUsualColumn)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(row, kLabColumn)->text(), QStringLiteral("20"));
    QCOMPARE(table->item(row, kMidtermColumn)->text(), QStringLiteral("30"));
    QCOMPARE(table->item(row, kFinalColumn)->text(), QStringLiteral("40"));
}

void CoursePageTest::addCourseValidation()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C000", "已有课程", 2.0, 20.0, 20.0, 20.0, 40.0)));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *addButton = buttonOf(&page, "addCourseButton");
    auto *table = tableOf(&page);
    QVERIFY(addButton && table);

    QString failure;
    const bool ok = runCourseDialog(
        [&]() { addButton->click(); },
        [&](QDialog *dialog, QString *fail) {
            auto *idEdit = dialog->findChild<QLineEdit *>("courseIdEdit");
            auto *nameEdit = dialog->findChild<QLineEdit *>("courseNameEdit");
            auto *creditSpin =
                dialog->findChild<QDoubleSpinBox *>("creditSpin");
            auto *usualSpin =
                dialog->findChild<QDoubleSpinBox *>("usualWeightSpin");
            auto *labSpin =
                dialog->findChild<QDoubleSpinBox *>("labWeightSpin");
            auto *midtermSpin =
                dialog->findChild<QDoubleSpinBox *>("midtermWeightSpin");
            auto *finalSpin =
                dialog->findChild<QDoubleSpinBox *>("finalWeightSpin");
            if (!idEdit || !nameEdit || !creditSpin || !usualSpin || !labSpin
                || !midtermSpin || !finalSpin) {
                *fail = QStringLiteral("新增弹窗缺少输入控件");
                return;
            }

            // 权重输入框自带 0–100 的范围限制。
            for (QDoubleSpinBox *spin :
                 {usualSpin, labSpin, midtermSpin, finalSpin}) {
                if (spin->minimum() != 0.0 || spin->maximum() != 100.0) {
                    *fail = QStringLiteral("权重输入范围不是 0–100");
                    return;
                }
            }

            const auto expectBlocked =
                [&](const QString &fragment) -> bool {
                const BoxPlanResult result = runWithMessageBoxes(
                    QStringList{QStringLiteral("确定")},
                    [&]() { clickDialogOk(dialog); });
                if (!dialog->isVisible()) {
                    *fail = QStringLiteral("输入无效时弹窗被关闭");
                    return false;
                }
                if (result.texts.isEmpty()) {
                    *fail = QStringLiteral("输入无效时没有提示：%1").arg(fragment);
                    return false;
                }
                if (!result.texts.first().contains(fragment)) {
                    *fail = QStringLiteral("提示内容不符，期望包含“%1”，实际为“%2”")
                                .arg(fragment, result.texts.first());
                    return false;
                }
                if (result.unexpectedBox || result.missingButton) {
                    *fail = QStringLiteral("提示框按钮处理异常");
                    return false;
                }
                return true;
            };

            // 1. 课程号和课程名为空。
            if (!expectBlocked(QStringLiteral("课程号不能为空"))) {
                return;
            }

            // 2. 课程名为空。
            idEdit->setText(QStringLiteral("C010"));
            if (!expectBlocked(QStringLiteral("课程名不能为空"))) {
                return;
            }

            // 3. 学分为 0。
            nameEdit->setText(QStringLiteral("测试课程"));
            creditSpin->setValue(0.0);
            if (!expectBlocked(QStringLiteral("学分必须大于 0"))) {
                return;
            }

            // 4. 权重合计为 90。
            creditSpin->setValue(2.0);
            usualSpin->setValue(20.0);
            labSpin->setValue(20.0);
            midtermSpin->setValue(20.0);
            finalSpin->setValue(30.0);
            if (!expectBlocked(QStringLiteral("权重之和必须为 100"))) {
                return;
            }

            // 5. 修正后可以新增。
            finalSpin->setValue(40.0);
            const BoxPlanResult result = runWithMessageBoxes(
                QStringList(), [&]() { clickDialogOk(dialog); });
            if (!result.texts.isEmpty()) {
                *fail = QStringLiteral("修正后仍出现提示：%1")
                            .arg(result.texts.join(QStringLiteral(" / ")));
                return;
            }
            if (dialog->isVisible()) {
                *fail = QStringLiteral("修正后弹窗没有关闭");
            }
        },
        &failure);
    QVERIFY2(ok, qPrintable(failure));

    QCOMPARE(int(store.courses().size()), 2);
    const Course *added = store.findCourse(QStringLiteral("C010"));
    QVERIFY(added);
    QCOMPARE(added->name, QStringLiteral("测试课程"));
    QCOMPARE(added->credit, 2.0);
    QCOMPARE(added->usualWeight, 20.0);
    QCOMPARE(added->labWeight, 20.0);
    QCOMPARE(added->midtermWeight, 20.0);
    QCOMPARE(added->finalWeight, 40.0);
    QCOMPARE(table->rowCount(), 2);
}

void CoursePageTest::addCourseDuplicateId()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "C++程序设计", 4.0, 20.0, 20.0, 20.0, 40.0)));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *addButton = buttonOf(&page, "addCourseButton");
    auto *table = tableOf(&page);
    QVERIFY(addButton && table);

    QString failure;
    const bool ok = runCourseDialog(
        [&]() { addButton->click(); },
        [&](QDialog *dialog, QString *fail) {
            if (!fillDialog(dialog, QStringLiteral("C001"),
                            QStringLiteral("重复课程"), 2.0, 20.0, 20.0,
                            20.0, 40.0, fail)) {
                return;
            }
            const BoxPlanResult result = runWithMessageBoxes(
                QStringList{QStringLiteral("确定")},
                [&]() { clickDialogOk(dialog); });
            if (!dialog->isVisible()) {
                *fail = QStringLiteral("课程号重复时弹窗被关闭");
                return;
            }
            if (result.texts.isEmpty()
                || !result.texts.first().contains(QStringLiteral("课程号已存在"))) {
                *fail = QStringLiteral("课程号重复时没有显示 DataStore 的错误");
                return;
            }

            // 改成不重复的课程号后可以成功。
            auto *idEdit = dialog->findChild<QLineEdit *>("courseIdEdit");
            if (!idEdit) {
                *fail = QStringLiteral("缺少课程号输入框");
                return;
            }
            idEdit->setText(QStringLiteral("C002"));
            const BoxPlanResult second = runWithMessageBoxes(
                QStringList(), [&]() { clickDialogOk(dialog); });
            if (!second.texts.isEmpty()) {
                *fail = QStringLiteral("修改课程号后仍出现提示");
                return;
            }
            if (dialog->isVisible()) {
                *fail = QStringLiteral("修改课程号后弹窗没有关闭");
            }
        },
        &failure);
    QVERIFY2(ok, qPrintable(failure));

    QCOMPARE(int(store.courses().size()), 2);
    QVERIFY(store.findCourse(QStringLiteral("C002")));
    QCOMPARE(table->rowCount(), 2);
}

void CoursePageTest::editCourse()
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

    const ScoreRecord *initialScore =
        store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));
    QVERIFY(initialScore);
    // 100 * 20% = 20，验证修改权重后由 DataStore 重新计算。
    QVERIFY(qFuzzyCompare(store.totalScore(*initialScore), 20.0));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    auto *editButton = buttonOf(&page, "editCourseButton");
    QVERIFY(table && editButton);

    const int row = rowOfCourse(table, QStringLiteral("C001"));
    QVERIFY(row >= 0);
    selectOnlyRow(table, row);
    QCOMPARE(selectedRowCount(table), 1);

    QString failure;
    const bool ok = runCourseDialog(
        [&]() { editButton->click(); },
        [&](QDialog *dialog, QString *fail) {
            auto *idEdit = dialog->findChild<QLineEdit *>("courseIdEdit");
            auto *nameEdit = dialog->findChild<QLineEdit *>("courseNameEdit");
            auto *creditSpin =
                dialog->findChild<QDoubleSpinBox *>("creditSpin");
            if (!idEdit || !nameEdit || !creditSpin) {
                *fail = QStringLiteral("编辑弹窗缺少控件");
                return;
            }

            // 回填且课程号不可修改。
            if (!idEdit->isReadOnly()) {
                *fail = QStringLiteral("编辑弹窗中课程号不是只读的");
                return;
            }
            if (idEdit->text() != QStringLiteral("C001")) {
                *fail = QStringLiteral("编辑弹窗没有回填课程号");
                return;
            }
            if (nameEdit->text() != QStringLiteral("C++程序设计")) {
                *fail = QStringLiteral("编辑弹窗没有回填课程名");
                return;
            }
            if (creditSpin->value() != 4.0
                || spinValue(dialog, "usualWeightSpin") != 20.0
                || spinValue(dialog, "labWeightSpin") != 20.0
                || spinValue(dialog, "midtermWeightSpin") != 20.0
                || spinValue(dialog, "finalWeightSpin") != 40.0) {
                *fail = QStringLiteral("编辑弹窗没有回填学分或权重");
                return;
            }

            auto *usualSpin =
                dialog->findChild<QDoubleSpinBox *>("usualWeightSpin");
            auto *labSpin = dialog->findChild<QDoubleSpinBox *>("labWeightSpin");
            auto *midtermSpin =
                dialog->findChild<QDoubleSpinBox *>("midtermWeightSpin");
            auto *finalSpin =
                dialog->findChild<QDoubleSpinBox *>("finalWeightSpin");
            if (!usualSpin || !labSpin || !midtermSpin || !finalSpin) {
                *fail = QStringLiteral("编辑弹窗缺少权重输入框");
                return;
            }

            nameEdit->setText(QStringLiteral("C++程序设计（进阶）"));
            creditSpin->setValue(3.5);

            // 权重合计为 40，应被拦截并保持弹窗。
            usualSpin->setValue(10.0);
            labSpin->setValue(10.0);
            midtermSpin->setValue(10.0);
            finalSpin->setValue(10.0);
            BoxPlanResult result = runWithMessageBoxes(
                QStringList{QStringLiteral("确定")},
                [&]() { clickDialogOk(dialog); });
            if (!dialog->isVisible()) {
                *fail = QStringLiteral("权重合计错误时编辑弹窗被关闭");
                return;
            }
            if (result.texts.isEmpty()
                || !result.texts.first().contains(
                    QStringLiteral("权重之和必须为 100"))) {
                *fail = QStringLiteral("编辑权重合计错误时没有提示");
                return;
            }

            // 修正为 40 / 10 / 20 / 30。
            usualSpin->setValue(40.0);
            labSpin->setValue(10.0);
            midtermSpin->setValue(20.0);
            finalSpin->setValue(30.0);
            result = runWithMessageBoxes(
                QStringList(), [&]() { clickDialogOk(dialog); });
            if (!result.texts.isEmpty()) {
                *fail = QStringLiteral("修正编辑输入后仍出现提示");
                return;
            }
            if (dialog->isVisible()) {
                *fail = QStringLiteral("修正后编辑弹窗没有关闭");
            }
        },
        &failure);
    QVERIFY2(ok, qPrintable(failure));

    const Course *updated = store.findCourse(QStringLiteral("C001"));
    QVERIFY(updated);
    QCOMPARE(updated->name, QStringLiteral("C++程序设计（进阶）"));
    QCOMPARE(updated->credit, 3.5);
    QCOMPARE(updated->usualWeight, 40.0);
    QCOMPARE(updated->labWeight, 10.0);
    QCOMPARE(updated->midtermWeight, 20.0);
    QCOMPARE(updated->finalWeight, 30.0);
    QCOMPARE(int(store.courses().size()), 1);

    // 页面只刷新表格，总评由 DataStore::totalScore() 按新权重重算。
    const ScoreRecord *finalScore =
        store.findScore(QStringLiteral("S001"), QStringLiteral("C001"));
    QVERIFY(finalScore);
    QVERIFY(qFuzzyCompare(store.totalScore(*finalScore), 40.0));

    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C001"));
    QCOMPARE(table->item(0, kNameColumn)->text(),
             QStringLiteral("C++程序设计（进阶）"));
    QCOMPARE(table->item(0, kCreditColumn)->text(), QStringLiteral("3.5"));
    QCOMPARE(table->item(0, kUsualColumn)->text(), QStringLiteral("40"));
    QCOMPARE(table->item(0, kLabColumn)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(0, kMidtermColumn)->text(), QStringLiteral("20"));
    QCOMPARE(table->item(0, kFinalColumn)->text(), QStringLiteral("30"));
}

void CoursePageTest::deleteCourses()
{
    DataStore store;
    Student student;
    student.id = QStringLiteral("S001");
    student.name = QStringLiteral("张三");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    QVERIFY(store.addStudent(student));
    QVERIFY(store.addCourse(
        makeCourse("C001", "无成绩课程", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C002", "有成绩课程", 3.0, 30.0, 0.0, 20.0, 50.0)));

    ScoreRecord score;
    score.studentId = QStringLiteral("S001");
    score.courseId = QStringLiteral("C002");
    score.usual = 80.0;
    score.lab = 0.0;
    score.midterm = 70.0;
    score.finalExam = 60.0;
    QVERIFY(store.setScore(score));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    auto *deleteButton = buttonOf(&page, "deleteCourseButton");
    QVERIFY(table && deleteButton);
    QCOMPARE(table->rowCount(), 2);

    // 没有选中行时提示。
    QCOMPARE(selectedRowCount(table), 0);
    BoxPlanResult result = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 1);
    QVERIFY(result.texts.first().contains(QStringLiteral("请先在表格中选择")));
    QCOMPARE(table->rowCount(), 2);

    // 取消确认，不删除。
    int row = rowOfCourse(table, QStringLiteral("C001"));
    QVERIFY(row >= 0);
    selectOnlyRow(table, row);
    result = runWithMessageBoxes(
        QStringList{QStringLiteral("取消")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 1);
    QVERIFY(result.texts.first().contains(QStringLiteral("确定要删除课程")));
    QVERIFY(store.findCourse(QStringLiteral("C001")));

    // 删除无成绩课程。
    result = runWithMessageBoxes(
        QStringList{QStringLiteral("删除")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 1);
    QVERIFY(!store.findCourse(QStringLiteral("C001")));
    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C002"));

    // 删除有成绩课程被拒绝，并显示原因。
    row = rowOfCourse(table, QStringLiteral("C002"));
    QVERIFY(row >= 0);
    selectOnlyRow(table, row);
    result = runWithMessageBoxes(
        QStringList{QStringLiteral("删除"), QStringLiteral("确定")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 2);
    QVERIFY(result.texts.at(1).contains(QStringLiteral("已有 1 条成绩")));
    QVERIFY(result.texts.at(1).contains(QStringLiteral("不能删除")));
    QVERIFY(store.findCourse(QStringLiteral("C002")));
    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C002"));
    QVERIFY(isRowChecked(table, rowOfCourse(table, QStringLiteral("C002"))));
}

void CoursePageTest::autoRefreshOnDataChange()
{
    DataStore store;
    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 0);

    // 新增后自动刷新。
    QVERIFY(store.addCourse(
        makeCourse("C900", "自动刷新测试", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C900"));
    QCOMPARE(table->item(0, kNameColumn)->text(), QStringLiteral("自动刷新测试"));
    QCOMPARE(table->item(0, kCreditColumn)->text(), QStringLiteral("2"));

    // 修改后自动刷新。
    Course updated = *store.findCourse(QStringLiteral("C900"));
    updated.name = QStringLiteral("自动刷新测试（已修改）");
    updated.credit = 3.0;
    updated.usualWeight = 50.0;
    updated.labWeight = 0.0;
    updated.midtermWeight = 10.0;
    updated.finalWeight = 40.0;
    QVERIFY(store.updateCourse(updated));
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kNameColumn)->text(),
             QStringLiteral("自动刷新测试（已修改）"));
    QCOMPARE(table->item(0, kCreditColumn)->text(), QStringLiteral("3"));
    QCOMPARE(table->item(0, kUsualColumn)->text(), QStringLiteral("50"));
    QCOMPARE(table->item(0, kLabColumn)->text(), QStringLiteral("0"));
    QCOMPARE(table->item(0, kMidtermColumn)->text(), QStringLiteral("10"));
    QCOMPARE(table->item(0, kFinalColumn)->text(), QStringLiteral("40"));

    // 删除后自动刷新。
    QVERIFY(store.removeCourse(QStringLiteral("C900")));
    QCOMPARE(table->rowCount(), 0);

    // 空数据时重复调用 refresh() 不崩溃。
    page.refresh();
    page.refresh();
    QCOMPARE(table->rowCount(), 0);
}

void CoursePageTest::multiSelect()
{
    DataStore store;
    QVERIFY(store.addCourse(
        makeCourse("C001", "课程一", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C002", "课程二", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C003", "课程三", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C004", "课程四", 2.0, 20.0, 20.0, 20.0, 40.0)));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    auto *editButton = buttonOf(&page, "editCourseButton");
    auto *multiButton = buttonOf(&page, "multiSelectButton");
    QVERIFY(table && editButton && multiButton);
    QCOMPARE(table->rowCount(), 4);
    QVERIFY(!multiButton->isChecked());
    QVERIFY(table->isColumnHidden(kCheckColumn));
    QCOMPARE(table->selectionMode(), QAbstractItemView::SingleSelection);

    multiButton->click();
    QVERIFY(multiButton->isChecked());
    QVERIFY(!table->isColumnHidden(kCheckColumn));
    QCOMPARE(table->selectionMode(), QAbstractItemView::ExtendedSelection);

    // 点击复选框：普通点击逐个累加，不破坏已有勾选。
    QVERIFY(clickCheckCell(table, 0));
    QCOMPARE(selectedRowCount(table), 1);
    QVERIFY(isRowChecked(table, 0));
    QVERIFY(clickCheckCell(table, 2));
    QCOMPARE(selectedRowCount(table), 2);
    QVERIFY(isRowChecked(table, 0));
    QVERIFY(isRowChecked(table, 2));
    QVERIFY(!isRowChecked(table, 1));

    // Ctrl+点击复选框：添加 / 取消单行。
    QVERIFY(clickCheckCell(table, 1, Qt::ControlModifier));
    QCOMPARE(selectedRowCount(table), 3);
    QVERIFY(isRowChecked(table, 1));
    QVERIFY(clickCheckCell(table, 0, Qt::ControlModifier));
    QCOMPARE(selectedRowCount(table), 2);
    QVERIFY(!isRowChecked(table, 0));

    // Shift+点击复选框：从上次点击行开始选择范围。
    selectOnlyRow(table, 0);
    QCOMPARE(selectedRowCount(table), 1);
    QVERIFY(clickCheckCell(table, 0));
    QCOMPARE(selectedRowCount(table), 0);
    QVERIFY(isRowChecked(table, 0) == false);
    QVERIFY(clickCheckCell(table, 0));
    QVERIFY(clickCheckCell(table, 2, Qt::ShiftModifier));
    QCOMPARE(selectedRowCount(table), 3);
    for (int row = 0; row < 3; ++row) {
        QVERIFY(isRowChecked(table, row));
    }
    QVERIFY(!isRowChecked(table, 3));

    // 普通单元格也支持 Ctrl/Shift 多选，复选框随之同步。
    table->clearSelection();
    QCOMPARE(selectedRowCount(table), 0);
    QVERIFY(!isRowChecked(table, 0));
    QVERIFY(clickCell(table, 0, kIdColumn));
    QCOMPARE(selectedRowCount(table), 1);
    QVERIFY(isRowChecked(table, 0));
    QVERIFY(clickCell(table, 2, kIdColumn, Qt::ShiftModifier));
    QCOMPARE(selectedRowCount(table), 3);
    QVERIFY(isRowChecked(table, 1));
    QVERIFY(isRowChecked(table, 2));
    QVERIFY(clickCell(table, 1, kIdColumn, Qt::ControlModifier));
    QCOMPARE(selectedRowCount(table), 2);
    QVERIFY(!isRowChecked(table, 1));

    // 多选时编辑按钮要求只选一门课程。
    const BoxPlanResult result = runWithMessageBoxes(
        QStringList{QStringLiteral("确定")},
        [&]() { editButton->click(); });
    QCOMPARE(result.texts.size(), 1);
    QVERIFY(result.texts.first().contains(
        QStringLiteral("请只选择一门课程进行编辑")));
}

void CoursePageTest::batchDeleteCourses()
{
    DataStore store;
    Student student;
    student.id = QStringLiteral("S001");
    student.name = QStringLiteral("张三");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    QVERIFY(store.addStudent(student));
    QVERIFY(store.addCourse(
        makeCourse("C001", "无成绩一", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C002", "无成绩二", 2.0, 20.0, 20.0, 20.0, 40.0)));
    QVERIFY(store.addCourse(
        makeCourse("C003", "有成绩课程", 3.0, 30.0, 0.0, 20.0, 50.0)));
    QVERIFY(store.addCourse(
        makeCourse("C004", "无成绩三", 2.0, 20.0, 20.0, 20.0, 40.0)));

    ScoreRecord score;
    score.studentId = QStringLiteral("S001");
    score.courseId = QStringLiteral("C003");
    score.usual = 80.0;
    score.lab = 0.0;
    score.midterm = 70.0;
    score.finalExam = 60.0;
    QVERIFY(store.setScore(score));

    CoursePage page(&store, counselorSession());
    showPage(page);
    auto *table = tableOf(&page);
    auto *deleteButton = buttonOf(&page, "deleteCourseButton");
    auto *multiButton = buttonOf(&page, "multiSelectButton");
    QVERIFY(table && deleteButton && multiButton);
    QCOMPARE(table->rowCount(), 4);
    multiButton->click();
    QVERIFY(multiButton->isChecked());
    QVERIFY(!table->isColumnHidden(kCheckColumn));

    // 勾选两门无成绩课程，一次删除。
    QVERIFY(clickCheckCell(table, rowOfCourse(table, QStringLiteral("C001"))));
    QVERIFY(clickCheckCell(table, rowOfCourse(table, QStringLiteral("C002"))));
    QCOMPARE(selectedRowCount(table), 2);
    BoxPlanResult result = runWithMessageBoxes(
        QStringList{QStringLiteral("删除")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 1);
    QVERIFY(result.texts.first().contains(QStringLiteral("2 门课程")));
    QVERIFY(!store.findCourse(QStringLiteral("C001")));
    QVERIFY(!store.findCourse(QStringLiteral("C002")));
    QVERIFY(store.findCourse(QStringLiteral("C003")));
    QVERIFY(store.findCourse(QStringLiteral("C004")));
    QCOMPARE(int(store.courses().size()), 2);
    QCOMPARE(table->rowCount(), 2);

    // 同时勾选有成绩课程和无成绩课程：无成绩的删除，有成绩的保留并提示原因。
    QVERIFY(clickCheckCell(table, rowOfCourse(table, QStringLiteral("C003"))));
    QVERIFY(clickCheckCell(table, rowOfCourse(table, QStringLiteral("C004"))));
    QCOMPARE(selectedRowCount(table), 2);
    result = runWithMessageBoxes(
        QStringList{QStringLiteral("删除"), QStringLiteral("确定")},
        [&]() { deleteButton->click(); });
    QCOMPARE(result.texts.size(), 2);
    QVERIFY(result.texts.first().contains(QStringLiteral("2 门课程")));
    QVERIFY(result.texts.at(1).contains(QStringLiteral("已删除 1 门课程")));
    QVERIFY(result.texts.at(1).contains(QStringLiteral("C003")));
    QVERIFY(result.texts.at(1).contains(QStringLiteral("不能删除")));
    QVERIFY(store.findCourse(QStringLiteral("C003")));
    QVERIFY(!store.findCourse(QStringLiteral("C004")));
    QCOMPARE(int(store.courses().size()), 1);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, kIdColumn)->text(), QStringLiteral("C003"));
    QVERIFY(isRowChecked(table, 0));
}

QTEST_MAIN(CoursePageTest)
#include "test_coursepage.moc"
