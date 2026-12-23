#include <QtTest>

#include "datastore.h"
#include "studentpage.h"
#include "user_session.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTimer>

#include <functional>

namespace {

constexpr int kSelectColumn = 0;
constexpr int kIdColumn = 1;
constexpr int kNameColumn = 2;
constexpr int kClassColumn = 3;
constexpr int kMajorColumn = 4;

bool isStudentDialog(QWidget *widget)
{
    return widget
        && widget->objectName() == QStringLiteral("studentDialog");
}

bool isMessageBox(QWidget *widget)
{
    return qobject_cast<QMessageBox *>(widget) != nullptr;
}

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

QLineEdit *lineEdit(QWidget *root, const QString &name)
{
    return root ? root->findChild<QLineEdit *>(name) : nullptr;
}

QPushButton *pushButton(QWidget *root, const QString &name)
{
    return root ? root->findChild<QPushButton *>(name) : nullptr;
}

void clickNamedButton(QWidget *root, const QString &name)
{
    QPushButton *button = pushButton(root, name);
    QVERIFY2(button, qPrintable(QStringLiteral("找不到按钮：%1").arg(name)));
    button->click();
}

void fillStudentDialog(QWidget *dialog,
                       const QString &id,
                       const QString &name,
                       const QString &className,
                       const QString &major)
{
    QLineEdit *idEdit = lineEdit(dialog, QStringLiteral("studentIdEdit"));
    QLineEdit *nameEdit = lineEdit(dialog, QStringLiteral("studentNameEdit"));
    QLineEdit *classEdit =
        lineEdit(dialog, QStringLiteral("studentClassNameEdit"));
    QLineEdit *majorEdit = lineEdit(dialog, QStringLiteral("studentMajorEdit"));
    QVERIFY2(idEdit, "缺少学号输入框");
    QVERIFY2(nameEdit, "缺少姓名输入框");
    QVERIFY2(classEdit, "缺少班级输入框");
    QVERIFY2(majorEdit, "缺少专业输入框");

    idEdit->setText(id);
    nameEdit->setText(name);
    classEdit->setText(className);
    majorEdit->setText(major);
}

// 在测试代码主动触发的模态对话框上按顺序执行预设动作。
// 这样 QDialog::exec() 的嵌套事件循环不会阻塞测试。
class ModalDriver : public QObject
{
public:
    struct Step
    {
        std::function<bool(QWidget *)> match;
        std::function<void(QWidget *)> act;
    };

    explicit ModalDriver(QObject *parent = nullptr)
        : QObject(parent)
    {
        m_timer.setInterval(5);
        connect(&m_timer, &QTimer::timeout, this, &ModalDriver::tick);
    }

    void add(std::function<bool(QWidget *)> match,
             std::function<void(QWidget *)> act)
    {
        m_steps.append(Step{std::move(match), std::move(act)});
        m_timer.start();
    }

    void reset()
    {
        m_steps.clear();
        m_failed = false;
        m_lastModal = nullptr;
        m_timer.stop();
    }

    bool wait(int timeoutMs = 5000)
    {
        QElapsedTimer timer;
        timer.start();
        QTest::qWait(20);
        while (!m_failed
               && (!m_steps.isEmpty()
                   || QApplication::activeModalWidget() != nullptr)
               && timer.elapsed() < timeoutMs) {
            QTest::qWait(5);
        }
        return !m_failed && m_steps.isEmpty()
            && QApplication::activeModalWidget() == nullptr;
    }

private:
    void tick()
    {
        QWidget *modal = QApplication::activeModalWidget();
        if (!modal) {
            m_lastModal = nullptr;
            if (m_steps.isEmpty()) {
                m_timer.stop();
            }
            return;
        }
        if (modal == m_lastModal) {
            return;
        }
        if (m_steps.isEmpty()) {
            m_failed = true;
            dismiss(modal);
            m_timer.stop();
            return;
        }

        Step step = m_steps.takeFirst();
        if (!step.match(modal)) {
            m_failed = true;
            m_steps.clear();
            dismiss(modal);
            m_timer.stop();
            return;
        }

        m_lastModal = modal;
        // 连续弹出的两个 QMessageBox 可能复用同一内存地址；
        // 旧框销毁时清掉记录，否则会把新框误认为“已经处理过”。
        connect(modal, &QObject::destroyed, this, [this, modal]() {
            if (m_lastModal == modal) {
                m_lastModal = nullptr;
            }
        });
        // 延后执行动作：动作里的点击可能同步弹出下一层模态框并阻塞，
        // 若在定时器回调中直接执行，本定时器就无法在下一层嵌套事件循环里再次触发。
        QPointer<QWidget> modalGuard(modal);
        QTimer::singleShot(0, this, [step, modalGuard]() {
            if (modalGuard) {
                step.act(modalGuard);
            }
        });
    }

    static void dismiss(QWidget *modal)
    {
        if (auto *dialog = qobject_cast<QDialog *>(modal)) {
            dialog->reject();
        } else {
            modal->close();
        }
    }

    QTimer m_timer;
    QList<Step> m_steps;
    QWidget *m_lastModal = nullptr;
    bool m_failed = false;
};

} // namespace

class StudentPageTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void emptyStoreRefreshIsSafe();
    void tableStructureAndReadOnlySelection();
    void tableShowsStoreData();
    void autoRefreshesOnStoreChanges();
    void searchByStudentIdAndName();
    void clearSearchRestoresAllRows();
    void addStudentSuccess();
    void addRejectsEmptyFields_data();
    void addRejectsEmptyFields();
    void addRejectsDuplicateId();
    void addCancelDoesNotInsert();
    void editPrefillsAndUpdatesRow();
    void deleteWithoutSelectionShowsHint();
    void deleteCancelKeepsStudent();
    void deleteRemovesStudentAfterConfirmation();
    void deleteRejectedWhenStudentHasScores();
    void multiSelectToggleEnablesCheckboxColumn();
    void multiSelectCheckboxClicksAccumulate();
    void multiSelectShiftCtrlSelectionSyncsChecks();
    void multiSelectDeleteSelectedStudents();
    void multiSelectDeleteReportsFailures();
    void columnWidthsCanBeAdjustedAndSurviveRefresh();
    void defaultColumnWidthsFitContentUntilUserResizes();

private:
    bool addStudent(const QString &id,
                    const QString &name,
                    const QString &className = QStringLiteral("计科2401"),
                    const QString &major = QStringLiteral("计算机科学与技术"));
    QTableWidget *table() const;
    QString cell(int row, int column) const;
    int visibleRowCount() const;
    QPushButton *pageButton(const QString &name) const;
    void clickCell(int row,
                   int column,
                   Qt::KeyboardModifiers modifiers = Qt::NoModifier);
    Qt::CheckState checkState(int row) const;
    QStringList selectedIds() const;
    void enterMultiSelect();

    void expectDialogOk(const QString &id,
                        const QString &name,
                        const QString &className,
                        const QString &major);
    void expectCancelDialog();
    void expectMessageBox(const QString &mustContain,
                          QMessageBox::StandardButton button);
    void expectMessageBoxContaining(const QStringList &parts,
                                    QMessageBox::StandardButton button);

    DataStore *m_store = nullptr;
    StudentPage *m_page = nullptr;
    ModalDriver m_driver;
};

void StudentPageTest::init()
{
    m_driver.reset();
    m_store = new DataStore;
    m_page = new StudentPage(m_store, counselorSession());
    m_page->resize(1100, 640);
    m_page->show();
    QTest::qWait(20);
}

void StudentPageTest::cleanup()
{
    m_driver.reset();
    if (QWidget *modal = QApplication::activeModalWidget()) {
        if (auto *dialog = qobject_cast<QDialog *>(modal)) {
            dialog->reject();
        } else {
            modal->close();
        }
        QTest::qWait(10);
    }
    delete m_page;
    m_page = nullptr;
    delete m_store;
    m_store = nullptr;
    QApplication::processEvents();
}

bool StudentPageTest::addStudent(const QString &id,
                                 const QString &name,
                                 const QString &className,
                                 const QString &major)
{
    Student student;
    student.id = id;
    student.name = name;
    student.className = className;
    student.major = major;
    return m_store->addStudent(student);
}

QTableWidget *StudentPageTest::table() const
{
    return m_page->findChild<QTableWidget *>(QStringLiteral("studentTable"));
}

QString StudentPageTest::cell(int row, int column) const
{
    const QTableWidgetItem *item = table()->item(row, column);
    return item ? item->text() : QString();
}

int StudentPageTest::visibleRowCount() const
{
    int count = 0;
    for (int row = 0; row < table()->rowCount(); ++row) {
        if (!table()->isRowHidden(row)) {
            ++count;
        }
    }
    return count;
}

QPushButton *StudentPageTest::pageButton(const QString &name) const
{
    return m_page->findChild<QPushButton *>(name);
}

void StudentPageTest::clickCell(int row,
                                int column,
                                Qt::KeyboardModifiers modifiers)
{
    QTableWidget *t = table();
    QTableWidgetItem *item = t->item(row, column);
    QVERIFY2(item, "单元格不存在");
    const QRect rect = t->visualItemRect(item);
    QVERIFY2(rect.isValid(), "单元格不可见");
    QTest::mouseClick(t->viewport(), Qt::LeftButton, modifiers, rect.center());
    QTest::qWait(10);
}

Qt::CheckState StudentPageTest::checkState(int row) const
{
    const QTableWidgetItem *item = table()->item(row, kSelectColumn);
    return item ? item->checkState() : Qt::Unchecked;
}

QStringList StudentPageTest::selectedIds() const
{
    QStringList ids;
    const QModelIndexList rows =
        table()->selectionModel()->selectedRows(kSelectColumn);
    for (const QModelIndex &index : rows) {
        const QTableWidgetItem *item = table()->item(index.row(), kIdColumn);
        if (item) {
            ids.append(item->text());
        }
    }
    return ids;
}

void StudentPageTest::enterMultiSelect()
{
    QPushButton *multi = pageButton(QStringLiteral("multiSelectButton"));
    QVERIFY(multi);
    multi->click();
    QVERIFY(multi->isChecked());
    QTest::qWait(20);
}

void StudentPageTest::expectDialogOk(const QString &id,
                                     const QString &name,
                                     const QString &className,
                                     const QString &major)
{
    m_driver.add(isStudentDialog, [id, name, className, major](QWidget *dialog) {
        fillStudentDialog(dialog, id, name, className, major);
        clickNamedButton(dialog, QStringLiteral("studentDialogOkButton"));
    });
}

void StudentPageTest::expectCancelDialog()
{
    m_driver.add(isStudentDialog, [](QWidget *dialog) {
        clickNamedButton(dialog, QStringLiteral("studentDialogCancelButton"));
    });
}

void StudentPageTest::expectMessageBox(const QString &mustContain,
                                       QMessageBox::StandardButton button)
{
    m_driver.add(isMessageBox, [mustContain, button](QWidget *widget) {
        auto *box = qobject_cast<QMessageBox *>(widget);
        QVERIFY(box);
        if (!mustContain.isEmpty()) {
            QVERIFY2(box->text().contains(mustContain),
                     qPrintable(QStringLiteral("消息框文字不符：%1")
                                    .arg(box->text())));
        }
        QAbstractButton *target = box->button(button);
        QVERIFY2(target, "消息框按钮不存在");
        target->click();
    });
}

void StudentPageTest::expectMessageBoxContaining(
    const QStringList &parts,
    QMessageBox::StandardButton button)
{
    m_driver.add(isMessageBox, [parts, button](QWidget *widget) {
        auto *box = qobject_cast<QMessageBox *>(widget);
        QVERIFY(box);
        for (const QString &part : parts) {
            QVERIFY2(box->text().contains(part),
                     qPrintable(QStringLiteral("消息框文字缺少“%1”：%2")
                                    .arg(part, box->text())));
        }
        QAbstractButton *target = box->button(button);
        QVERIFY2(target, "消息框按钮不存在");
        target->click();
    });
}

void StudentPageTest::emptyStoreRefreshIsSafe()
{
    QCOMPARE(table()->rowCount(), 0);
    QCOMPARE(table()->columnCount(), 5);
    QVERIFY(table()->isColumnHidden(kSelectColumn));

    m_page->refresh();
    m_page->refresh();
    QCOMPARE(table()->rowCount(), 0);

    QLabel *countLabel =
        m_page->findChild<QLabel *>(QStringLiteral("studentCountLabel"));
    QVERIFY(countLabel);
    QVERIFY(countLabel->text().contains(QStringLiteral("0")));
}

void StudentPageTest::tableStructureAndReadOnlySelection()
{
    QCOMPARE(table()->columnCount(), 5);
    QVERIFY(table()->horizontalHeaderItem(kSelectColumn));
    QCOMPARE(table()->horizontalHeaderItem(kSelectColumn)->text(),
             QStringLiteral("选择"));

    const QStringList expectedHeaders{
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("班级"),
        QStringLiteral("专业"),
    };
    for (int column = 0; column < expectedHeaders.size(); ++column) {
        const int tableColumn = kIdColumn + column;
        QVERIFY(table()->horizontalHeaderItem(tableColumn));
        QCOMPARE(table()->horizontalHeaderItem(tableColumn)->text(),
                 expectedHeaders.at(column));
    }

    QVERIFY(table()->isColumnHidden(kSelectColumn));
    QVERIFY(table()->editTriggers() == QAbstractItemView::NoEditTriggers);
    QCOMPARE(table()->selectionBehavior(), QAbstractItemView::SelectRows);
    QCOMPARE(table()->selectionMode(), QAbstractItemView::SingleSelection);
    QVERIFY(table()->alternatingRowColors());
    QVERIFY(!table()->horizontalHeader()->stretchLastSection());
    for (int column = 0; column < table()->columnCount(); ++column) {
        QCOMPARE(table()->horizontalHeader()->sectionResizeMode(column),
                 QHeaderView::Interactive);
    }
}

void StudentPageTest::tableShowsStoreData()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三"),
                       QStringLiteral("计科2401"),
                       QStringLiteral("计算机科学与技术")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四"),
                       QStringLiteral("软工2401"), QStringLiteral("软件工程")));

    m_page->refresh();
    QCOMPARE(table()->rowCount(), 2);
    QCOMPARE(cell(0, kIdColumn), QStringLiteral("20260001"));
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("张三"));
    QCOMPARE(cell(0, kClassColumn), QStringLiteral("计科2401"));
    QCOMPARE(cell(0, kMajorColumn), QStringLiteral("计算机科学与技术"));
    QCOMPARE(cell(1, kIdColumn), QStringLiteral("20260002"));
    QCOMPARE(cell(1, kNameColumn), QStringLiteral("李四"));
    QCOMPARE(cell(1, kClassColumn), QStringLiteral("软工2401"));
    QCOMPARE(cell(1, kMajorColumn), QStringLiteral("软件工程"));

    // 单元格不可编辑
    QVERIFY(!(table()->item(0, kNameColumn)->flags() & Qt::ItemIsEditable));
}

void StudentPageTest::autoRefreshesOnStoreChanges()
{
    QSignalSpy spy(m_store, &DataStore::changed);

    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("张三"));

    Student updated =
        *m_store->findStudent(QStringLiteral("20260001"));
    updated.name = QStringLiteral("张三丰");
    updated.className = QStringLiteral("计科2402");
    updated.major = QStringLiteral("软件工程");
    QString error;
    QVERIFY2(m_store->updateStudent(updated, &error), qPrintable(error));
    QCOMPARE(spy.count(), 2);
    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("张三丰"));
    QCOMPARE(cell(0, kClassColumn), QStringLiteral("计科2402"));
    QCOMPARE(cell(0, kMajorColumn), QStringLiteral("软件工程"));

    QVERIFY2(m_store->removeStudent(QStringLiteral("20260001"), &error),
             qPrintable(error));
    QCOMPARE(spy.count(), 3);
    QCOMPARE(table()->rowCount(), 0);
}

void StudentPageTest::searchByStudentIdAndName()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四"),
                       QStringLiteral("软工2401"), QStringLiteral("软件工程")));
    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("张敏"),
                       QStringLiteral("计科2402"),
                       QStringLiteral("计算机科学与技术")));
    QCOMPARE(table()->rowCount(), 3);

    QLineEdit *search =
        m_page->findChild<QLineEdit *>(QStringLiteral("studentSearchEdit"));
    QVERIFY(search);

    search->setText(QStringLiteral("张"));
    QCOMPARE(visibleRowCount(), 2);
    QVERIFY(!table()->isRowHidden(0));
    QVERIFY(table()->isRowHidden(1));
    QVERIFY(!table()->isRowHidden(2));

    search->setText(QStringLiteral("20260002"));
    QCOMPARE(visibleRowCount(), 1);
    QVERIFY(table()->isRowHidden(0));
    QVERIFY(!table()->isRowHidden(1));

    search->setText(QStringLiteral("不存在"));
    QCOMPARE(visibleRowCount(), 0);

    search->clear();
    QCOMPARE(visibleRowCount(), 3);
}

void StudentPageTest::clearSearchRestoresAllRows()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四"),
                       QStringLiteral("软工2401"), QStringLiteral("软件工程")));

    QLineEdit *search =
        m_page->findChild<QLineEdit *>(QStringLiteral("studentSearchEdit"));
    QPushButton *clearButton =
        m_page->findChild<QPushButton *>(QStringLiteral("clearStudentSearchButton"));
    QVERIFY(search);
    QVERIFY(clearButton);

    search->setText(QStringLiteral("张"));
    QCOMPARE(visibleRowCount(), 1);

    clearButton->click();
    QVERIFY(search->text().isEmpty());
    QCOMPARE(visibleRowCount(), 2);
    QCOMPARE(table()->rowCount(), 2);
}

void StudentPageTest::addStudentSuccess()
{
    QPushButton *addButton = pageButton(QStringLiteral("addStudentButton"));
    QVERIFY(addButton);

    expectDialogOk(QStringLiteral("20260009"), QStringLiteral("赵六"),
                   QStringLiteral("计科2401"),
                   QStringLiteral("计算机科学与技术"));
    addButton->click();
    QVERIFY2(m_driver.wait(), "新增学生弹窗流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    const Student *student = m_store->findStudent(QStringLiteral("20260009"));
    QVERIFY(student);
    QCOMPARE(student->name, QStringLiteral("赵六"));
    QCOMPARE(student->className, QStringLiteral("计科2401"));
    QCOMPARE(student->major, QStringLiteral("计算机科学与技术"));

    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kIdColumn), QStringLiteral("20260009"));
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("赵六"));
    QVERIFY(table()->selectionModel()->isRowSelected(0, QModelIndex()));
}

void StudentPageTest::addRejectsEmptyFields_data()
{
    QTest::addColumn<QString>("fieldObjectName");
    QTest::addColumn<QString>("expectedMessage");

    QTest::newRow("学号为空") << QStringLiteral("studentIdEdit")
                             << QStringLiteral("学号不能为空");
    QTest::newRow("姓名为空") << QStringLiteral("studentNameEdit")
                             << QStringLiteral("姓名不能为空");
    QTest::newRow("班级为空") << QStringLiteral("studentClassNameEdit")
                             << QStringLiteral("班级不能为空");
    QTest::newRow("专业为空") << QStringLiteral("studentMajorEdit")
                             << QStringLiteral("专业不能为空");
}

void StudentPageTest::addRejectsEmptyFields()
{
    QFETCH(QString, fieldObjectName);
    QFETCH(QString, expectedMessage);

    QPushButton *addButton = pageButton(QStringLiteral("addStudentButton"));
    QVERIFY(addButton);

    m_driver.add(isStudentDialog, [fieldObjectName](QWidget *dialog) {
        fillStudentDialog(dialog, QStringLiteral("20269999"),
                          QStringLiteral("测试学生"), QStringLiteral("计科2401"),
                          QStringLiteral("计算机科学与技术"));
        QLineEdit *field = lineEdit(dialog, fieldObjectName);
        QVERIFY2(field, "找不到待清空的输入框");
        field->setText(QString());
        clickNamedButton(dialog, QStringLiteral("studentDialogOkButton"));
    });
    expectMessageBox(expectedMessage, QMessageBox::Ok);
    expectCancelDialog();

    addButton->click();
    QVERIFY2(m_driver.wait(), "空字段校验弹窗流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(0));
    QCOMPARE(table()->rowCount(), 0);
}

void StudentPageTest::addRejectsDuplicateId()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));

    QPushButton *addButton = pageButton(QStringLiteral("addStudentButton"));
    QVERIFY(addButton);

    expectDialogOk(QStringLiteral("20260001"), QStringLiteral("李四"),
                   QStringLiteral("计科2401"),
                   QStringLiteral("计算机科学与技术"));
    expectMessageBox(QStringLiteral("学号已存在"), QMessageBox::Ok);
    expectCancelDialog();

    addButton->click();
    QVERIFY2(m_driver.wait(), "重复学号弹窗流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("张三"));
}

void StudentPageTest::addCancelDoesNotInsert()
{
    QPushButton *addButton = pageButton(QStringLiteral("addStudentButton"));
    QVERIFY(addButton);

    m_driver.add(isStudentDialog, [](QWidget *dialog) {
        fillStudentDialog(dialog, QStringLiteral("20260008"),
                          QStringLiteral("赵六"), QStringLiteral("计科2401"),
                          QStringLiteral("计算机科学与技术"));
        clickNamedButton(dialog, QStringLiteral("studentDialogCancelButton"));
    });

    addButton->click();
    QVERIFY2(m_driver.wait(), "取消新增流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(0));
    QCOMPARE(table()->rowCount(), 0);
}

void StudentPageTest::editPrefillsAndUpdatesRow()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(table()->rowCount() == 1);

    table()->selectRow(0);
    QCOMPARE(table()->currentRow(), 0);

    QPushButton *editButton = pageButton(QStringLiteral("editStudentButton"));
    QVERIFY(editButton);

    m_driver.add(isStudentDialog, [](QWidget *dialog) {
        QLineEdit *idEdit = lineEdit(dialog, QStringLiteral("studentIdEdit"));
        QLineEdit *nameEdit =
            lineEdit(dialog, QStringLiteral("studentNameEdit"));
        QLineEdit *classEdit =
            lineEdit(dialog, QStringLiteral("studentClassNameEdit"));
        QLineEdit *majorEdit =
            lineEdit(dialog, QStringLiteral("studentMajorEdit"));
        QVERIFY(idEdit);
        QVERIFY(nameEdit);
        QVERIFY(classEdit);
        QVERIFY(majorEdit);

        QVERIFY(idEdit->isReadOnly());
        QCOMPARE(idEdit->text(), QStringLiteral("20260001"));
        QCOMPARE(nameEdit->text(), QStringLiteral("张三"));
        QCOMPARE(classEdit->text(), QStringLiteral("计科2401"));
        QCOMPARE(majorEdit->text(), QStringLiteral("计算机科学与技术"));

        nameEdit->setText(QStringLiteral("张三丰"));
        classEdit->setText(QStringLiteral("软工2402"));
        majorEdit->setText(QStringLiteral("软件工程"));
        clickNamedButton(dialog, QStringLiteral("studentDialogOkButton"));
    });

    editButton->click();
    QVERIFY2(m_driver.wait(), "编辑学生弹窗流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    const Student *student = m_store->findStudent(QStringLiteral("20260001"));
    QVERIFY(student);
    QCOMPARE(student->id, QStringLiteral("20260001"));
    QCOMPARE(student->name, QStringLiteral("张三丰"));
    QCOMPARE(student->className, QStringLiteral("软工2402"));
    QCOMPARE(student->major, QStringLiteral("软件工程"));

    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kIdColumn), QStringLiteral("20260001"));
    QCOMPARE(cell(0, kNameColumn), QStringLiteral("张三丰"));
    QCOMPARE(cell(0, kClassColumn), QStringLiteral("软工2402"));
    QCOMPARE(cell(0, kMajorColumn), QStringLiteral("软件工程"));
    QVERIFY(table()->selectionModel()->isRowSelected(0, QModelIndex()));
}

void StudentPageTest::deleteWithoutSelectionShowsHint()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(!table()->selectionModel()->hasSelection());

    QPushButton *deleteButton =
        pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("请先选中"), QMessageBox::Ok);

    deleteButton->click();
    QVERIFY2(m_driver.wait(), "无选中提示流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QCOMPARE(table()->rowCount(), 1);
}

void StudentPageTest::deleteCancelKeepsStudent()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    table()->selectRow(0);

    QPushButton *deleteButton =
        pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("确定要删除"), QMessageBox::No);

    deleteButton->click();
    QVERIFY2(m_driver.wait(), "取消删除流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QVERIFY(m_store->findStudent(QStringLiteral("20260001")));
    QCOMPARE(table()->rowCount(), 1);
}

void StudentPageTest::deleteRemovesStudentAfterConfirmation()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    table()->selectRow(0);

    QPushButton *deleteButton =
        pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("确定要删除"), QMessageBox::Yes);

    deleteButton->click();
    QVERIFY2(m_driver.wait(), "确认删除流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(0));
    QCOMPARE(table()->rowCount(), 0);
}

void StudentPageTest::deleteRejectedWhenStudentHasScores()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));

    Course course;
    course.id = QStringLiteral("C001");
    course.name = QStringLiteral("C++程序设计");
    course.credit = 4.0;
    course.usualWeight = 20.0;
    course.labWeight = 20.0;
    course.midtermWeight = 20.0;
    course.finalWeight = 40.0;
    QString error;
    QVERIFY2(m_store->addCourse(course, &error), qPrintable(error));

    ScoreRecord score;
    score.studentId = QStringLiteral("20260001");
    score.courseId = QStringLiteral("C001");
    score.usual = 80.0;
    score.lab = 85.0;
    score.midterm = 70.0;
    score.finalExam = 90.0;
    QVERIFY2(m_store->setScore(score, &error), qPrintable(error));

    table()->selectRow(0);
    QPushButton *deleteButton =
        pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("确定要删除"), QMessageBox::Yes);
    expectMessageBox(QStringLiteral("不能删除"), QMessageBox::Ok);

    deleteButton->click();
    QVERIFY2(m_driver.wait(), "有成绩学生删除拦截流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QVERIFY(m_store->findStudent(QStringLiteral("20260001")));
    QCOMPARE(table()->rowCount(), 1);
}

void StudentPageTest::multiSelectToggleEnablesCheckboxColumn()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));

    QTableWidget *t = table();
    QPushButton *multi = pageButton(QStringLiteral("multiSelectButton"));
    QPushButton *edit = pageButton(QStringLiteral("editStudentButton"));
    QPushButton *deleteButton = pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(multi);
    QVERIFY(edit);
    QVERIFY(deleteButton);

    QVERIFY(multi->isCheckable());
    QVERIFY(!multi->isChecked());
    QVERIFY(t->isColumnHidden(kSelectColumn));
    QCOMPARE(t->selectionMode(), QAbstractItemView::SingleSelection);
    QVERIFY(edit->isEnabled());
    QVERIFY(deleteButton->text().contains(QStringLiteral("删除选中学生")));

    multi->click();
    QVERIFY(multi->isChecked());
    QVERIFY(!t->isColumnHidden(kSelectColumn));
    QCOMPARE(t->selectionMode(), QAbstractItemView::ExtendedSelection);
    QVERIFY(!edit->isEnabled());
    QVERIFY(deleteButton->text().contains(QStringLiteral("删除所选学生")));

    QLabel *countLabel =
        m_page->findChild<QLabel *>(QStringLiteral("studentCountLabel"));
    QVERIFY(countLabel);
    QVERIFY(countLabel->text().contains(QStringLiteral("已选 0 人")));

    multi->click();
    QVERIFY(!multi->isChecked());
    QVERIFY(t->isColumnHidden(kSelectColumn));
    QCOMPARE(t->selectionMode(), QAbstractItemView::SingleSelection);
    QVERIFY(edit->isEnabled());
    QVERIFY(deleteButton->text().contains(QStringLiteral("删除选中学生")));
}

void StudentPageTest::multiSelectCheckboxClicksAccumulate()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四"),
                       QStringLiteral("软工2401"), QStringLiteral("软件工程")));
    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("王五"),
                       QStringLiteral("计科2402"),
                       QStringLiteral("计算机科学与技术")));
    QVERIFY(addStudent(QStringLiteral("20260004"), QStringLiteral("赵六"),
                       QStringLiteral("软工2402"), QStringLiteral("软件工程")));
    enterMultiSelect();

    clickCell(0, kSelectColumn);
    QCOMPARE(checkState(0), Qt::Checked);
    QCOMPARE(static_cast<int>(selectedIds().size()), 1);
    QVERIFY(selectedIds().contains(QStringLiteral("20260001")));

    clickCell(2, kSelectColumn);
    QCOMPARE(checkState(0), Qt::Checked);
    QCOMPARE(checkState(1), Qt::Unchecked);
    QCOMPARE(checkState(2), Qt::Checked);
    QCOMPARE(static_cast<int>(selectedIds().size()), 2);
    QVERIFY(selectedIds().contains(QStringLiteral("20260003")));

    QLabel *countLabel =
        m_page->findChild<QLabel *>(QStringLiteral("studentCountLabel"));
    QVERIFY(countLabel);
    QVERIFY(countLabel->text().contains(QStringLiteral("已选 2 人")));

    clickCell(0, kSelectColumn);
    QCOMPARE(checkState(0), Qt::Unchecked);
    QCOMPARE(checkState(2), Qt::Checked);
    QCOMPARE(static_cast<int>(selectedIds().size()), 1);
    QVERIFY(selectedIds().contains(QStringLiteral("20260003")));

    // 退出多选模式后只保留一个选中行。
    QPushButton *multi = pageButton(QStringLiteral("multiSelectButton"));
    QVERIFY(multi);
    multi->click();
    QVERIFY(!multi->isChecked());
    QVERIFY(table()->isColumnHidden(kSelectColumn));
    QCOMPARE(static_cast<int>(
                 table()->selectionModel()->selectedRows().size()),
             1);
}

void StudentPageTest::multiSelectShiftCtrlSelectionSyncsChecks()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四")));
    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("王五")));
    QVERIFY(addStudent(QStringLiteral("20260004"), QStringLiteral("赵六")));
    enterMultiSelect();

    clickCell(0, kNameColumn);
    QCOMPARE(static_cast<int>(selectedIds().size()), 1);
    QVERIFY(selectedIds().contains(QStringLiteral("20260001")));
    QCOMPARE(checkState(0), Qt::Checked);

    clickCell(2, kNameColumn, Qt::ControlModifier);
    QCOMPARE(static_cast<int>(selectedIds().size()), 2);
    QVERIFY(selectedIds().contains(QStringLiteral("20260001")));
    QVERIFY(selectedIds().contains(QStringLiteral("20260003")));
    QCOMPARE(checkState(0), Qt::Checked);
    QCOMPARE(checkState(1), Qt::Unchecked);
    QCOMPARE(checkState(2), Qt::Checked);

    clickCell(0, kNameColumn);
    QCOMPARE(static_cast<int>(selectedIds().size()), 1);
    clickCell(2, kNameColumn, Qt::ShiftModifier);
    QCOMPARE(static_cast<int>(selectedIds().size()), 3);
    QVERIFY(selectedIds().contains(QStringLiteral("20260001")));
    QVERIFY(selectedIds().contains(QStringLiteral("20260002")));
    QVERIFY(selectedIds().contains(QStringLiteral("20260003")));
    QCOMPARE(checkState(0), Qt::Checked);
    QCOMPARE(checkState(1), Qt::Checked);
    QCOMPARE(checkState(2), Qt::Checked);
    QCOMPARE(checkState(3), Qt::Unchecked);

    QLabel *countLabel =
        m_page->findChild<QLabel *>(QStringLiteral("studentCountLabel"));
    QVERIFY(countLabel);
    QVERIFY(countLabel->text().contains(QStringLiteral("已选 3 人")));

    clickCell(1, kNameColumn, Qt::ControlModifier);
    QCOMPARE(static_cast<int>(selectedIds().size()), 2);
    QCOMPARE(checkState(1), Qt::Unchecked);
    QVERIFY(countLabel->text().contains(QStringLiteral("已选 2 人")));
}

void StudentPageTest::multiSelectDeleteSelectedStudents()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四")));
    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("王五")));
    enterMultiSelect();

    clickCell(0, kSelectColumn);
    clickCell(2, kSelectColumn);
    QCOMPARE(static_cast<int>(selectedIds().size()), 2);

    QPushButton *deleteButton = pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("确定要删除选中的 2 名学生"),
                     QMessageBox::Yes);
    deleteButton->click();
    QVERIFY2(m_driver.wait(), "多选删除流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QVERIFY(!m_store->findStudent(QStringLiteral("20260001")));
    QVERIFY(m_store->findStudent(QStringLiteral("20260002")));
    QVERIFY(!m_store->findStudent(QStringLiteral("20260003")));
    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kIdColumn), QStringLiteral("20260002"));

    QPushButton *multi = pageButton(QStringLiteral("multiSelectButton"));
    QVERIFY(multi);
    QVERIFY(multi->isChecked());
    QVERIFY(!table()->isColumnHidden(kSelectColumn));
    QCOMPARE(checkState(0), Qt::Unchecked);
    QVERIFY(table()->selectionModel()->selectedRows().isEmpty());
}

void StudentPageTest::multiSelectDeleteReportsFailures()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四")));
    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("王五")));

    Course course;
    course.id = QStringLiteral("C001");
    course.name = QStringLiteral("C++程序设计");
    course.credit = 4.0;
    course.usualWeight = 20.0;
    course.labWeight = 20.0;
    course.midtermWeight = 20.0;
    course.finalWeight = 40.0;
    QString error;
    QVERIFY2(m_store->addCourse(course, &error), qPrintable(error));

    ScoreRecord score;
    score.studentId = QStringLiteral("20260002");
    score.courseId = QStringLiteral("C001");
    score.usual = 80.0;
    score.lab = 85.0;
    score.midterm = 70.0;
    score.finalExam = 90.0;
    QVERIFY2(m_store->setScore(score, &error), qPrintable(error));

    enterMultiSelect();
    clickCell(0, kSelectColumn);
    clickCell(1, kSelectColumn);
    clickCell(2, kSelectColumn);
    QCOMPARE(static_cast<int>(selectedIds().size()), 3);

    QPushButton *deleteButton = pageButton(QStringLiteral("deleteStudentButton"));
    QVERIFY(deleteButton);

    expectMessageBox(QStringLiteral("确定要删除选中的 3 名学生"),
                     QMessageBox::Yes);
    expectMessageBoxContaining(
        QStringList{QStringLiteral("不能删除"), QStringLiteral("20260002")},
        QMessageBox::Ok);
    deleteButton->click();
    QVERIFY2(m_driver.wait(), "多选删除失败提示流程未完成");

    QCOMPARE(m_store->students().size(), std::size_t(1));
    QVERIFY(m_store->findStudent(QStringLiteral("20260002")));
    QCOMPARE(table()->rowCount(), 1);
    QCOMPARE(cell(0, kIdColumn), QStringLiteral("20260002"));
    QCOMPARE(checkState(0), Qt::Checked);
    QVERIFY(table()->selectionModel()->isRowSelected(0, QModelIndex()));

    QLabel *countLabel =
        m_page->findChild<QLabel *>(QStringLiteral("studentCountLabel"));
    QVERIFY(countLabel);
    QVERIFY(countLabel->text().contains(QStringLiteral("已选 1 人")));
}

void StudentPageTest::columnWidthsCanBeAdjustedAndSurviveRefresh()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三")));
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("李四"),
                       QStringLiteral("软工2401"), QStringLiteral("软件工程")));
    QTest::qWait(20);

    QTableWidget *t = table();
    QHeaderView *header = t->horizontalHeader();
    QVERIFY(header);
    for (int column = 0; column < t->columnCount(); ++column) {
        QCOMPARE(header->sectionResizeMode(column), QHeaderView::Interactive);
    }
    QVERIFY(!header->stretchLastSection());

    // 真实模拟鼠标拖动“学号”列头的右边界分隔线。
    const int beforeDrag = header->sectionSize(kIdColumn);
    const QPoint handle(header->sectionPosition(kIdColumn) + beforeDrag - 1,
                        header->height() / 2);
    QTest::mousePress(header->viewport(), Qt::LeftButton, Qt::NoModifier, handle);
    QTest::mouseMove(header->viewport(), handle + QPoint(60, 0), 10);
    QTest::mouseRelease(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                        handle + QPoint(60, 0));
    QTest::qWait(20);
    QVERIFY2(header->sectionSize(kIdColumn) > beforeDrag,
             qPrintable(QStringLiteral("拖动前 %1，拖动后 %2")
                            .arg(beforeDrag)
                            .arg(header->sectionSize(kIdColumn))));

    // 模拟用户拖动后的列宽（学号、姓名、专业，含最后一列）。
    t->setColumnWidth(kIdColumn, 180);
    t->setColumnWidth(kNameColumn, 140);
    t->setColumnWidth(kMajorColumn, 260);
    QCOMPARE(t->columnWidth(kIdColumn), 180);
    QCOMPARE(t->columnWidth(kNameColumn), 140);
    QCOMPARE(t->columnWidth(kMajorColumn), 260);

    // 刷新（数据变化）不应覆盖用户调整后的列宽。
    m_page->refresh();
    QTest::qWait(10);
    QCOMPARE(t->columnWidth(kIdColumn), 180);
    QCOMPARE(t->columnWidth(kNameColumn), 140);
    QCOMPARE(t->columnWidth(kMajorColumn), 260);

    // 切换多选模式也不应覆盖用户调整后的列宽。
    enterMultiSelect();
    QCOMPARE(t->columnWidth(kIdColumn), 180);
    QCOMPARE(t->columnWidth(kNameColumn), 140);
    QCOMPARE(t->columnWidth(kMajorColumn), 260);
    QVERIFY(!t->isColumnHidden(kSelectColumn));
    QVERIFY(t->columnWidth(kSelectColumn) > 0);
}

void StudentPageTest::defaultColumnWidthsFitContentUntilUserResizes()
{
    QVERIFY(addStudent(QStringLiteral("20260001"), QStringLiteral("张三"),
                       QStringLiteral("计科2401"),
                       QStringLiteral("计算机科学与技术")));
    QTest::qWait(20);

    QTableWidget *t = table();
    QHeaderView *header = t->horizontalHeader();

    auto checkContentFits = [&]() {
        const QFontMetrics headerMetrics(header->font());
        const QFontMetrics cellMetrics(t->font());
        for (int column = kIdColumn; column <= kMajorColumn; ++column) {
            const QString headerText = t->horizontalHeaderItem(column)->text();
            int needed = headerMetrics.horizontalAdvance(headerText);
            for (int row = 0; row < t->rowCount(); ++row) {
                needed = qMax(needed,
                              cellMetrics.horizontalAdvance(cell(row, column)));
            }
            QVERIFY2(t->columnWidth(column) >= needed,
                     qPrintable(QStringLiteral("列 %1 宽 %2 小于文字需要 %3")
                                    .arg(column)
                                    .arg(t->columnWidth(column))
                                    .arg(needed)));
        }
    };

    // 默认状态（用户未拖动过）列宽覆盖表头和全部单元格文字。
    checkContentFits();

    const int oldNameWidth = t->columnWidth(kNameColumn);
    const int oldClassWidth = t->columnWidth(kClassColumn);
    const int oldMajorWidth = t->columnWidth(kMajorColumn);

    // 用户未手动调整过列宽时，新增更长内容后自动重新适配，避免默认遮挡文字。
    QVERIFY(addStudent(QStringLiteral("20260002"), QStringLiteral("欧阳娜娜同学"),
                       QStringLiteral("计算机科学与技术2401班"),
                       QStringLiteral("计算机科学与技术（嵌入式系统方向）")));
    QTest::qWait(20);
    QVERIFY(t->columnWidth(kNameColumn) > oldNameWidth);
    QVERIFY(t->columnWidth(kClassColumn) > oldClassWidth);
    QVERIFY(t->columnWidth(kMajorColumn) > oldMajorWidth);
    checkContentFits();

    const int nameAfterFit = t->columnWidth(kNameColumn);
    const int classAfterFit = t->columnWidth(kClassColumn);
    const int majorAfterFit = t->columnWidth(kMajorColumn);

    // 先真实拖动一次“学号”列边界，确认进入用户手动列宽状态。
    const QPoint dragHandle(header->sectionPosition(kIdColumn)
                                + header->sectionSize(kIdColumn) - 1,
                            header->height() / 2);
    QTest::mousePress(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                      dragHandle);
    QTest::mouseMove(header->viewport(), dragHandle + QPoint(20, 0), 10);
    QTest::mouseRelease(header->viewport(), Qt::LeftButton, Qt::NoModifier,
                        dragHandle + QPoint(20, 0));
    QTest::qWait(20);

    // 用户手动调整过列宽后，后续刷新不再自动覆盖其列宽。
    const int userWidth = t->columnWidth(kIdColumn) + 40;
    t->setColumnWidth(kIdColumn, userWidth);
    QCOMPARE(t->columnWidth(kIdColumn), userWidth);

    QVERIFY(addStudent(QStringLiteral("20260003"), QStringLiteral("非常非常长的学生姓名"),
                       QStringLiteral("超长的班级名称用于测试"),
                       QStringLiteral("超长的专业名称用于验证用户列宽不被覆盖")));
    QTest::qWait(20);
    QCOMPARE(t->columnWidth(kIdColumn), userWidth);
    QCOMPARE(t->columnWidth(kNameColumn), nameAfterFit);
    QCOMPARE(t->columnWidth(kClassColumn), classAfterFit);
    QCOMPARE(t->columnWidth(kMajorColumn), majorAfterFit);
}

QTEST_MAIN(StudentPageTest)
#include "tst_studentpage.moc"
