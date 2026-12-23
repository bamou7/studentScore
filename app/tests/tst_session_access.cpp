#include "coursepage.h"
#include "datastore.h"
#include "mainwindow.h"
#include "permissions.h"
#include "querypage.h"
#include "roleselectdialog.h"
#include "scorepage.h"
#include "studentpage.h"
#include "user_session.h"
#include "warningpage.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QtTest>

namespace {

Student makeStudent(const QString &id, const QString &name,
                    const QString &className = QStringLiteral("计科2401"),
                    const QString &major = QStringLiteral("计算机科学与技术"))
{
    Student student;
    student.id = id;
    student.name = name;
    student.className = className;
    student.major = major;
    return student;
}

Course makeCourse(const QString &id, const QString &name,
                  double credit, double usual, double lab,
                  double midterm, double finalExam)
{
    Course course;
    course.id = id;
    course.name = name;
    course.credit = credit;
    course.usualWeight = usual;
    course.labWeight = lab;
    course.midtermWeight = midterm;
    course.finalWeight = finalExam;
    return course;
}

ScoreRecord makeScore(const QString &studentId, const QString &courseId,
                      double usual, double lab, double midterm,
                      double finalExam)
{
    ScoreRecord score;
    score.studentId = studentId;
    score.courseId = courseId;
    score.usual = usual;
    score.lab = lab;
    score.midterm = midterm;
    score.finalExam = finalExam;
    return score;
}

bool buildDemoStore(DataStore &store)
{
    return store.addStudent(makeStudent(QStringLiteral("20260001"), QStringLiteral("张三")))
        && store.addStudent(makeStudent(QStringLiteral("20260002"), QStringLiteral("李四")))
        && store.addStudent(makeStudent(QStringLiteral("20260003"), QStringLiteral("王五"),
                                        QStringLiteral("软工2401"), QStringLiteral("软件工程")))
        && store.addCourse(makeCourse(QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                      4.0, 20.0, 20.0, 20.0, 40.0))
        && store.addCourse(makeCourse(QStringLiteral("C002"), QStringLiteral("高等数学"),
                                      3.0, 30.0, 0.0, 20.0, 50.0))
        && store.setScore(makeScore(QStringLiteral("20260001"), QStringLiteral("C001"),
                                    80.0, 85.0, 70.0, 90.0))
        && store.setScore(makeScore(QStringLiteral("20260001"), QStringLiteral("C002"),
                                    75.0, 0.0, 65.0, 78.0))
        && store.setScore(makeScore(QStringLiteral("20260002"), QStringLiteral("C001"),
                                    70.0, 60.0, 55.0, 65.0))
        && store.setScore(makeScore(QStringLiteral("20260002"), QStringLiteral("C002"),
                                    40.0, 0.0, 35.0, 45.0))
        && store.setScore(makeScore(QStringLiteral("20260003"), QStringLiteral("C001"),
                                    55.0, 50.0, 45.0, 40.0))
        && store.setScore(makeScore(QStringLiteral("20260003"), QStringLiteral("C002"),
                                    50.0, 0.0, 48.0, 42.0));
}

UserSession makeSession(UserRole role, const QString &userId = QString(),
                        const QString &displayName = QString())
{
    UserSession session;
    session.role = role;
    session.userId = userId;
    session.displayName = displayName;
    return session;
}

QStringList tabTexts(MainWindow &window)
{
    QStringList result;
    auto *tabs = window.findChild<QTabWidget *>(QStringLiteral("mainTabs"));
    if (!tabs) {
        return result;
    }
    for (int i = 0; i < tabs->count(); ++i) {
        result << tabs->tabText(i);
    }
    return result;
}

void prepareMainWindowData()
{
    DataStore store;
    if (!buildDemoStore(store)) {
        return;
    }
    store.save(QDir(QCoreApplication::applicationDirPath())
                   .filePath(QStringLiteral("data/student_scores.json")));
}

} // namespace

class SessionAccessTests : public QObject
{
    Q_OBJECT

private slots:
    void permissionsMatrix();
    void roleDialogReturnsFourSessions();
    void roleDialogRequiresStudentSelection();
    void adminCanEditEverything();
    void tableColumnsFitAndKeepManualWidths();
    void clickSelectedRowAgainClearsSelection();
    void startupIdentityDialogReturnsSession();
    void switchIdentityActionOpensDialogAndRebuilds();
    void mainWindowTabsFollowSessionImmediately();
    void teacherStudentPageIsReadOnly();
    void counselorScorePageIsReadOnly();
    void teacherCanEditScoresAndViewWarningsOnly();
    void counselorCanEditRules();
    void studentQueryShowsOnlyOwnData();
    void studentWarningShowsOnlyOwnState();
};

void SessionAccessTests::permissionsMatrix()
{
    const UserSession student = makeSession(UserRole::Student, QStringLiteral("20260002"),
                                            QStringLiteral("李四"));
    const UserSession teacher = makeSession(UserRole::Teacher, QString(), QStringLiteral("老师"));
    const UserSession counselor = makeSession(UserRole::Counselor, QString(), QStringLiteral("辅导员"));
    const UserSession admin = makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));

    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Students));
    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Courses));
    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Scores));
    QVERIFY(Permissions::canViewPage(student, Permissions::Page::Query));
    QVERIFY(Permissions::canViewPage(student, Permissions::Page::Warning));
    QVERIFY(!Permissions::canEditStudents(student));
    QVERIFY(!Permissions::canEditCourses(student));
    QVERIFY(!Permissions::canEditScores(student));
    QVERIFY(!Permissions::canEditWarningRules(student));
    QVERIFY(Permissions::isOwnDataOnly(student));
    QVERIFY(!Permissions::canSaveData(student));

    for (Permissions::Page page : {
             Permissions::Page::Students, Permissions::Page::Courses,
             Permissions::Page::Scores, Permissions::Page::Query,
             Permissions::Page::Warning }) {
        QVERIFY(Permissions::canViewPage(teacher, page));
        QVERIFY(Permissions::canViewPage(counselor, page));
        QVERIFY(Permissions::canViewPage(admin, page));
    }
    QVERIFY(!Permissions::canEditStudents(teacher));
    QVERIFY(Permissions::canEditCourses(teacher));
    QVERIFY(Permissions::canEditScores(teacher));
    QVERIFY(!Permissions::canEditWarningRules(teacher));
    QVERIFY(!Permissions::isOwnDataOnly(teacher));
    QVERIFY(Permissions::canSaveData(teacher));

    QVERIFY(Permissions::canEditStudents(counselor));
    QVERIFY(Permissions::canEditCourses(counselor));
    QVERIFY(!Permissions::canEditScores(counselor));
    QVERIFY(Permissions::canEditWarningRules(counselor));
    QVERIFY(!Permissions::isOwnDataOnly(counselor));
    QVERIFY(Permissions::canSaveData(counselor));

    QVERIFY(Permissions::canEditStudents(admin));
    QVERIFY(Permissions::canEditCourses(admin));
    QVERIFY(Permissions::canEditScores(admin));
    QVERIFY(Permissions::canEditWarningRules(admin));
    QVERIFY(!Permissions::isOwnDataOnly(admin));
    QVERIFY(Permissions::canViewAllData(admin));
    QVERIFY(Permissions::canSaveData(admin));
}

void SessionAccessTests::roleDialogReturnsFourSessions()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));

    {
        RoleSelectDialog dialog(&store);
        auto *studentRadio = dialog.findChild<QRadioButton *>(QStringLiteral("studentRoleRadio"));
        auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("roleStudentCombo"));
        auto *ok = dialog.findChild<QPushButton *>(QStringLiteral("roleConfirmButton"));
        QVERIFY(studentRadio && combo && ok);
        QVERIFY(studentRadio->isChecked());
        QVERIFY(!ok->isEnabled());
        const int index = combo->findData(QStringLiteral("20260002"));
        QVERIFY(index >= 0);
        combo->setCurrentIndex(index);
        QVERIFY(ok->isEnabled());
        dialog.accept();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        const UserSession session = dialog.session();
        QCOMPARE(session.role, UserRole::Student);
        QCOMPARE(session.userId, QStringLiteral("20260002"));
        QCOMPARE(session.displayName, QStringLiteral("李四"));
        QVERIFY(!session.authenticated);
    }

    {
        RoleSelectDialog dialog(&store);
        auto *teacherRadio = dialog.findChild<QRadioButton *>(QStringLiteral("teacherRoleRadio"));
        QVERIFY(teacherRadio);
        teacherRadio->setChecked(true);
        dialog.accept();
        const UserSession session = dialog.session();
        QCOMPARE(session.role, UserRole::Teacher);
        QVERIFY(session.userId.isEmpty());
        QCOMPARE(session.displayName, QStringLiteral("老师"));
        QVERIFY(!session.authenticated);
    }

    {
        RoleSelectDialog dialog(&store);
        auto *counselorRadio = dialog.findChild<QRadioButton *>(QStringLiteral("counselorRoleRadio"));
        QVERIFY(counselorRadio);
        counselorRadio->setChecked(true);
        dialog.accept();
        const UserSession session = dialog.session();
        QCOMPARE(session.role, UserRole::Counselor);
        QVERIFY(session.userId.isEmpty());
        QCOMPARE(session.displayName, QStringLiteral("辅导员"));
        QVERIFY(!session.authenticated);
    }

    {
        RoleSelectDialog dialog(&store);
        auto *adminRadio = dialog.findChild<QRadioButton *>(QStringLiteral("adminRoleRadio"));
        QVERIFY(adminRadio);
        adminRadio->setChecked(true);
        dialog.accept();
        const UserSession session = dialog.session();
        QCOMPARE(session.role, UserRole::Admin);
        QVERIFY(session.userId.isEmpty());
        QCOMPARE(session.displayName, QStringLiteral("管理员"));
        QVERIFY(!session.authenticated);
    }
}

void SessionAccessTests::roleDialogRequiresStudentSelection()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));

    RoleSelectDialog dialog(&store);
    auto *combo = dialog.findChild<QComboBox *>(QStringLiteral("roleStudentCombo"));
    auto *ok = dialog.findChild<QPushButton *>(QStringLiteral("roleConfirmButton"));
    QVERIFY(combo && ok);
    QVERIFY(!ok->isEnabled());
    dialog.accept();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Rejected));

    DataStore emptyStore;
    RoleSelectDialog emptyDialog(&emptyStore);
    auto *studentRadio = emptyDialog.findChild<QRadioButton *>(QStringLiteral("studentRoleRadio"));
    auto *teacherRadio = emptyDialog.findChild<QRadioButton *>(QStringLiteral("teacherRoleRadio"));
    QVERIFY(studentRadio && teacherRadio);
    QVERIFY(!studentRadio->isEnabled());
    QVERIFY(teacherRadio->isChecked());
}

void SessionAccessTests::startupIdentityDialogReturnsSession()
{
    prepareMainWindowData();
    MainWindow window;

    QTimer driver;
    QElapsedTimer elapsed;
    driver.setInterval(10);
    elapsed.start();
    connect(&driver, &QTimer::timeout, &window, [&]() {
        auto *dialog = window.findChild<RoleSelectDialog *>();
        if (!dialog) {
            if (elapsed.elapsed() > 4000) {
                if (QWidget *modal = QApplication::activeModalWidget()) {
                    modal->close();
                }
            }
            return;
        }
        auto *teacher = dialog->findChild<QRadioButton *>(QStringLiteral("teacherRoleRadio"));
        if (teacher) {
            teacher->setChecked(true);
        }
        driver.stop();
        dialog->accept();
    });
    driver.start();
    QVERIFY(window.selectInitialSession());
    QVERIFY(window.session().role == UserRole::Teacher);
    QCOMPARE(tabTexts(window), QStringList({
        QStringLiteral("学生管理"), QStringLiteral("课程管理"),
        QStringLiteral("成绩录入"), QStringLiteral("查询统计"),
        QStringLiteral("学业预警")}));
    QVERIFY(window.findChild<QueryPage *>());
}

void SessionAccessTests::switchIdentityActionOpensDialogAndRebuilds()
{
    prepareMainWindowData();
    MainWindow window;
    window.setSession(makeSession(UserRole::Teacher, QString(), QStringLiteral("老师")));
    window.show();
    QTest::qWait(20);

    auto *switchAction = window.findChild<QAction *>(QStringLiteral("switchIdentityAction"));
    QVERIFY(switchAction);

    QTimer driver;
    QElapsedTimer elapsed;
    driver.setInterval(10);
    elapsed.start();
    connect(&driver, &QTimer::timeout, &window, [&]() {
        auto *dialog = window.findChild<RoleSelectDialog *>();
        if (!dialog) {
            if (elapsed.elapsed() > 4000) {
                if (QWidget *modal = QApplication::activeModalWidget()) {
                    modal->close();
                }
            }
            return;
        }
        auto *student = dialog->findChild<QRadioButton *>(QStringLiteral("studentRoleRadio"));
        auto *combo = dialog->findChild<QComboBox *>(QStringLiteral("roleStudentCombo"));
        if (student && combo) {
            student->setChecked(true);
            const int index = combo->findData(QStringLiteral("20260002"));
            if (index >= 0) {
                combo->setCurrentIndex(index);
            }
        }
        driver.stop();
        dialog->accept();
    });
    driver.start();
    switchAction->trigger();

    QCOMPARE(window.session().role, UserRole::Student);
    QCOMPARE(window.session().userId, QStringLiteral("20260002"));
    QCOMPARE(tabTexts(window), QStringList({
        QStringLiteral("我的成绩"), QStringLiteral("我的预警")}));
    QVERIFY(!window.findChild<StudentPage *>());
    auto *query = window.findChild<QueryPage *>();
    QVERIFY(query);
    auto *table = query->findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("20260002"));
}

void SessionAccessTests::mainWindowTabsFollowSessionImmediately()
{
    prepareMainWindowData();
    MainWindow window;
    window.show();
    QTest::qWait(20);
    QVERIFY(window.findChildren<QToolBar *>().isEmpty());

    auto *saveAction = window.findChild<QAction *>(QStringLiteral("saveDataAction"));
    auto *reloadAction = window.findChild<QAction *>(QStringLiteral("reloadDataAction"));
    auto *switchAction = window.findChild<QAction *>(QStringLiteral("switchIdentityAction"));
    auto *quitAction = window.findChild<QAction *>(QStringLiteral("quitAction"));
    QVERIFY(saveAction && reloadAction && switchAction && quitAction);

    const QStringList allTabs{
        QStringLiteral("学生管理"), QStringLiteral("课程管理"),
        QStringLiteral("成绩录入"), QStringLiteral("查询统计"),
        QStringLiteral("学业预警")};

    const UserSession teacher = makeSession(UserRole::Teacher, QString(), QStringLiteral("老师"));
    window.setSession(teacher);
    QTest::qWait(20);
    QCOMPARE(tabTexts(window), allTabs);
    QVERIFY(saveAction->isVisible());
    QVERIFY(reloadAction->isVisible());
    QVERIFY(switchAction->isVisible());
    QVERIFY(quitAction->isVisible());
    QVERIFY(window.findChild<StudentPage *>());
    QVERIFY(window.findChild<CoursePage *>());
    QVERIFY(window.findChild<ScorePage *>());
    QVERIFY(window.findChild<QueryPage *>());
    QVERIFY(window.findChild<WarningPage *>());

    const UserSession counselor = makeSession(UserRole::Counselor, QString(), QStringLiteral("辅导员"));
    window.setSession(counselor);
    QTest::qWait(20);
    QCOMPARE(tabTexts(window), allTabs);
    QVERIFY(window.findChild<StudentPage *>());
    QVERIFY(window.findChild<ScorePage *>());

    const UserSession admin = makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));
    window.setSession(admin);
    QTest::qWait(20);
    QCOMPARE(tabTexts(window), allTabs);
    QVERIFY(window.findChild<StudentPage *>());
    QVERIFY(window.findChild<CoursePage *>());
    QVERIFY(window.findChild<ScorePage *>());
    QVERIFY(saveAction->isVisible());
    auto *dataStatus = window.findChild<QLabel *>(QStringLiteral("dataStatusLabel"));
    QVERIFY(dataStatus);
    QVERIFY(!dataStatus->text().contains(QStringLiteral("数据文件")));
    QVERIFY(!dataStatus->text().contains(QStringLiteral("student_scores")));

    const UserSession student = makeSession(UserRole::Student, QStringLiteral("20260002"),
                                            QStringLiteral("李四"));
    window.setSession(student);
    QTest::qWait(20);
    QCOMPARE(tabTexts(window), QStringList({QStringLiteral("我的成绩"),
                                             QStringLiteral("我的预警")}));
    QVERIFY(!window.findChild<StudentPage *>());
    QVERIFY(!window.findChild<CoursePage *>());
    QVERIFY(!window.findChild<ScorePage *>());
    QVERIFY(window.findChild<QueryPage *>());
    QVERIFY(window.findChild<WarningPage *>());
    QVERIFY(!saveAction->isVisible());
    QVERIFY(!reloadAction->isVisible());
    QVERIFY(switchAction->isVisible());
    QVERIFY(quitAction->isVisible());

    auto *identity = window.findChild<QLabel *>(QStringLiteral("identityLabel"));
    QVERIFY(identity);
    QVERIFY(identity->text().contains(QStringLiteral("学生")));
    QVERIFY(identity->text().contains(QStringLiteral("李四")));

    // 通过主窗口内实际挂载的学生查询页确认数据范围也立即变化。
    auto *query = window.findChild<QueryPage *>();
    auto *table = query ? query->findChild<QTableWidget *>(QStringLiteral("scoreTable")) : nullptr;
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 2);
    for (int row = 0; row < table->rowCount(); ++row) {
        QCOMPARE(table->item(row, 0)->text(), QStringLiteral("20260002"));
    }

    // “退出”按钮对应 QAction，触发后主窗口关闭。
    QVERIFY(window.isVisible());
    quitAction->trigger();
    QVERIFY(!window.isVisible());
}

void SessionAccessTests::adminCanEditEverything()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession admin = makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));

    {
        StudentPage page(&store, admin);
        page.show();
        QTest::qWait(20);
        for (const QString &name : {
                 QStringLiteral("addStudentButton"),
                 QStringLiteral("editStudentButton"),
                 QStringLiteral("deleteStudentButton"),
                 QStringLiteral("multiSelectButton")}) {
            auto *button = page.findChild<QPushButton *>(name);
            QVERIFY(button);
            QVERIFY(button->isVisible());
        }
    }
    {
        CoursePage page(&store, admin);
        page.show();
        QTest::qWait(20);
        for (const QString &name : {
                 QStringLiteral("addCourseButton"),
                 QStringLiteral("editCourseButton"),
                 QStringLiteral("deleteCourseButton")}) {
            auto *button = page.findChild<QPushButton *>(name);
            QVERIFY(button);
            QVERIFY(button->isVisible());
        }
    }
    {
        ScorePage page(&store, admin);
        page.show();
        QTest::qWait(20);
        auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
        auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
        auto *spin = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreUsualSpin"));
        QVERIFY(save && remove && spin);
        QVERIFY(save->isVisible());
        QVERIFY(remove->isVisible());
        QVERIFY(!spin->isReadOnly());
    }
    {
        WarningPage page(&store, admin);
        page.show();
        QTest::qWait(20);
        auto *ruleGroup = page.findChild<QGroupBox *>(QStringLiteral("warningRuleGroup"));
        auto *apply = page.findChild<QPushButton *>(QStringLiteral("applyRuleButton"));
        QVERIFY(ruleGroup && apply);
        QVERIFY(ruleGroup->isEnabled());
        QVERIFY(apply->isVisible());
    }
}

void SessionAccessTests::tableColumnsFitAndKeepManualWidths()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession admin = makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));

    const auto verifyFit = [](QTableWidget *table, int first, int last) {
        QHeaderView *header = table->horizontalHeader();
        const QFontMetrics headerMetrics(header->font());
        const QFontMetrics cellMetrics(table->font());
        for (int column = first; column <= last; ++column) {
            int needed = qMax(header->sectionSizeHint(column),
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
                     qPrintable(QStringLiteral("列 %1 宽度 %2 < 内容/表头所需 %3")
                                    .arg(column)
                                    .arg(table->columnWidth(column))
                                    .arg(needed)));
        }
    };
    const auto dragAndVerifyKept = [](QTableWidget *table, QWidget *page, int column) {
        QHeaderView *header = table->horizontalHeader();
        const int before = table->columnWidth(column);
        const QPoint start(header->sectionPosition(column) + before - 1,
                           header->height() / 2);
        const QPoint end = start + QPoint(28, 0);
        QTest::mousePress(header->viewport(), Qt::LeftButton, Qt::NoModifier, start);
        QTest::mouseMove(header->viewport(), end, 10);
        QTest::mouseRelease(header->viewport(), Qt::LeftButton, Qt::NoModifier, end);
        QTest::qWait(30);
        const int manualWidth = table->columnWidth(column);
        QVERIFY2(manualWidth > before,
                 qPrintable(QStringLiteral("列 %1 拖动前 %2，拖动后 %3")
                                .arg(column).arg(before).arg(manualWidth)));
        QMetaObject::invokeMethod(page, "refresh", Qt::DirectConnection);
        QTest::qWait(20);
        QCOMPARE(table->columnWidth(column), manualWidth);
    };

    {
        StudentPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("studentTable"));
        QVERIFY(table);
        verifyFit(table, 1, 4);
    }
    {
        CoursePage page(&store, admin);
        page.show();
        QTest::qWait(40);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("courseTable"));
        QVERIFY(table);
        verifyFit(table, 1, 6);
        dragAndVerifyKept(table, &page, 2);
    }
    {
        ScorePage page(&store, admin);
        page.show();
        QTest::qWait(40);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
        QVERIFY(table);
        verifyFit(table, 0, 7);
        dragAndVerifyKept(table, &page, 0);
    }
    {
        QueryPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
        auto *failTable = page.findChild<QTableWidget *>(QStringLiteral("failTable"));
        QVERIFY(table && failTable);
        verifyFit(table, 0, 7);
        verifyFit(failTable, 0, 2);
        dragAndVerifyKept(table, &page, 0);
        dragAndVerifyKept(failTable, &page, 0);
    }
    {
        WarningPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("warningTable"));
        QVERIFY(table);
        verifyFit(table, 0, 4);
        dragAndVerifyKept(table, &page, 0);
    }
}

void SessionAccessTests::clickSelectedRowAgainClearsSelection()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession admin = makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));

    const auto verifySecondClickClears = [](QTableWidget *table, int row, int column) {
        QVERIFY(table);
        const QTableWidgetItem *item = table->item(row, column);
        QVERIFY(item);
        const QPoint point = table->visualItemRect(item).center();
        table->clearSelection();
        QTest::qWait(10);
        QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTest::qWait(20);
        QVERIFY2(!table->selectionModel()->selectedRows().isEmpty(),
                 "第一次点击没有选中行");

        // 超过双击间隔再点同一行，确保是“再次单击”而不是双击。
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
        QTest::qWait(20);
        QVERIFY2(table->selectionModel()->selectedRows().isEmpty(),
                 "再次点击已选行后没有取消选择");
    };

    {
        StudentPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("studentTable")), 0, 1);
    }
    {
        CoursePage page(&store, admin);
        page.show();
        QTest::qWait(40);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("courseTable")), 0, 2);
    }
    {
        ScorePage page(&store, admin);
        page.show();
        QTest::qWait(40);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("scoreTable")), 0, 1);
    }
    {
        QueryPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("scoreTable")), 0, 1);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("failTable")), 0, 1);
    }
    {
        WarningPage page(&store, admin);
        page.show();
        QTest::qWait(40);
        verifySecondClickClears(page.findChild<QTableWidget *>(
                                    QStringLiteral("warningTable")), 0, 1);
    }
}

void SessionAccessTests::teacherStudentPageIsReadOnly()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession teacher = makeSession(UserRole::Teacher, QString(), QStringLiteral("老师"));
    StudentPage page(&store, teacher);
    page.show();
    QTest::qWait(20);

    for (const QString &name : {
             QStringLiteral("addStudentButton"),
             QStringLiteral("editStudentButton"),
             QStringLiteral("deleteStudentButton"),
             QStringLiteral("multiSelectButton")}) {
        auto *button = page.findChild<QPushButton *>(name);
        QVERIFY(button);
        QVERIFY(!button->isVisible());
    }
    auto *table = page.findChild<QTableWidget *>(QStringLiteral("studentTable"));
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 3);
    QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
}

void SessionAccessTests::counselorScorePageIsReadOnly()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession counselor = makeSession(UserRole::Counselor, QString(), QStringLiteral("辅导员"));
    ScorePage page(&store, counselor);
    page.show();
    QTest::qWait(20);

    auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
    auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
    QVERIFY(save && remove);
    QVERIFY(!save->isVisible());
    QVERIFY(!remove->isVisible());

    for (const QString &name : {
             QStringLiteral("scoreUsualSpin"), QStringLiteral("scoreLabSpin"),
             QStringLiteral("scoreMidtermSpin"), QStringLiteral("scoreFinalSpin")}) {
        auto *spin = page.findChild<QDoubleSpinBox *>(name);
        QVERIFY(spin);
        QVERIFY(spin->isReadOnly());
    }
    auto *group = page.findChild<QGroupBox *>(QStringLiteral("scoreEntryGroup"));
    QVERIFY(group);
    QVERIFY(group->title().contains(QStringLiteral("只读")));

    const int before = static_cast<int>(store.scores().size());
    QMetaObject::invokeMethod(&page, "saveScore", Qt::DirectConnection);
    QCOMPARE(static_cast<int>(store.scores().size()), before);
}

void SessionAccessTests::teacherCanEditScoresAndViewWarningsOnly()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession teacher = makeSession(UserRole::Teacher, QString(), QStringLiteral("老师"));

    ScorePage scorePage(&store, teacher);
    scorePage.show();
    QTest::qWait(20);
    auto *save = scorePage.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
    QVERIFY(save);
    QVERIFY(save->isVisible());
    auto *spin = scorePage.findChild<QDoubleSpinBox *>(QStringLiteral("scoreUsualSpin"));
    QVERIFY(spin);
    QVERIFY(!spin->isReadOnly());

    WarningPage warningPage(&store, teacher);
    warningPage.show();
    QTest::qWait(20);
    auto *ruleGroup = warningPage.findChild<QGroupBox *>(QStringLiteral("warningRuleGroup"));
    auto *apply = warningPage.findChild<QPushButton *>(QStringLiteral("applyRuleButton"));
    auto *table = warningPage.findChild<QTableWidget *>(QStringLiteral("warningTable"));
    QVERIFY(ruleGroup && apply && table);
    QVERIFY(!ruleGroup->isEnabled());
    QVERIFY(!apply->isVisible());
    QCOMPARE(table->rowCount(), 2);

    const WarningRule before = store.warningRule();
    QMetaObject::invokeMethod(&warningPage, "applyRule", Qt::DirectConnection);
    const WarningRule after = store.warningRule();
    QCOMPARE(after.passLine, before.passLine);
    QCOMPARE(after.averageLine, before.averageLine);
    QCOMPARE(after.failCountLine, before.failCountLine);
}

void SessionAccessTests::counselorCanEditRules()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    const UserSession counselor = makeSession(UserRole::Counselor, QString(), QStringLiteral("辅导员"));
    WarningPage page(&store, counselor);
    page.show();
    QTest::qWait(20);

    auto *ruleGroup = page.findChild<QGroupBox *>(QStringLiteral("warningRuleGroup"));
    auto *apply = page.findChild<QPushButton *>(QStringLiteral("applyRuleButton"));
    auto *passLine = page.findChild<QDoubleSpinBox *>(QStringLiteral("passLineSpin"));
    QVERIFY(ruleGroup && apply && passLine);
    QVERIFY(ruleGroup->isEnabled());
    QVERIFY(apply->isVisible());
    passLine->setValue(50.0);
    apply->click();
    QTest::qWait(20);
    QCOMPARE(store.warningRule().passLine, 50.0);
}

void SessionAccessTests::studentQueryShowsOnlyOwnData()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));
    // 额外加一门该学生没有成绩的课程，确认学生课程筛选不会显示无关课程。
    Course extra = makeCourse(QStringLiteral("C003"), QStringLiteral("大学物理"),
                              2.0, 20.0, 20.0, 20.0, 40.0);
    QVERIFY(store.addCourse(extra));

    const UserSession student = makeSession(UserRole::Student, QStringLiteral("20260002"),
                                            QStringLiteral("李四"));
    QueryPage page(&store, student);
    page.show();
    QTest::qWait(20);

    auto *studentFilter = page.findChild<QComboBox *>(QStringLiteral("studentFilterCombo"));
    auto *courseFilter = page.findChild<QComboBox *>(QStringLiteral("courseFilterCombo"));
    auto *search = page.findChild<QLineEdit *>(QStringLiteral("searchEdit"));
    auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    auto *failTable = page.findChild<QTableWidget *>(QStringLiteral("failTable"));
    auto *count = page.findChild<QLabel *>(QStringLiteral("countLabel"));
    auto *average = page.findChild<QLabel *>(QStringLiteral("studentAverageLabel"));
    QVERIFY(studentFilter && courseFilter && search && table && failTable && count && average);

    QCOMPARE(studentFilter->count(), 1);
    QCOMPARE(studentFilter->currentData().toString(), QStringLiteral("20260002"));
    QVERIFY(!studentFilter->isEnabled());
    QVERIFY(!search->isVisible());
    QCOMPARE(courseFilter->count(), 3);
    for (int i = 0; i < courseFilter->count(); ++i) {
        QVERIFY(courseFilter->itemData(i).toString() != QStringLiteral("C003"));
    }

    QCOMPARE(table->rowCount(), 2);
    for (int row = 0; row < table->rowCount(); ++row) {
        QCOMPARE(table->item(row, 0)->text(), QStringLiteral("20260002"));
        QCOMPARE(table->item(row, 1)->text(), QStringLiteral("李四"));
    }
    QCOMPARE(failTable->rowCount(), 1);
    QCOMPARE(failTable->item(0, 0)->text(), QStringLiteral("20260002"));
    QCOMPARE(count->text(), QStringLiteral("2"));
    QVERIFY(average->text().contains(QStringLiteral("20260002")));
    QVERIFY(average->text().contains(QStringLiteral("李四")));
}

void SessionAccessTests::studentWarningShowsOnlyOwnState()
{
    DataStore store;
    QVERIFY(buildDemoStore(store));

    {
        const UserSession student = makeSession(UserRole::Student, QStringLiteral("20260002"),
                                                QStringLiteral("李四"));
        WarningPage page(&store, student);
        page.show();
        QTest::qWait(20);
        auto *ruleGroup = page.findChild<QGroupBox *>(QStringLiteral("warningRuleGroup"));
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("warningTable"));
        auto *summary = page.findChild<QLabel *>(QStringLiteral("warningSummaryLabel"));
        QVERIFY(ruleGroup && table && summary);
        QVERIFY(!ruleGroup->isVisible());
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("20260002"));
        QCOMPARE(table->item(0, 1)->text(), QStringLiteral("李四"));
        QVERIFY(table->item(0, 4)->text().contains(QStringLiteral("红色预警")));
        QVERIFY(summary->text().contains(QStringLiteral("本人预警等级")));
        QVERIFY(summary->text().contains(QStringLiteral("红色预警")));
        QVERIFY(!summary->text().contains(QStringLiteral("张三")));
        QVERIFY(!summary->text().contains(QStringLiteral("王五")));
    }

    {
        const UserSession student = makeSession(UserRole::Student, QStringLiteral("20260001"),
                                                QStringLiteral("张三"));
        WarningPage page(&store, student);
        page.show();
        QTest::qWait(20);
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("warningTable"));
        auto *summary = page.findChild<QLabel *>(QStringLiteral("warningSummaryLabel"));
        QVERIFY(table && summary);
        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(table->item(0, 0)->text(), QStringLiteral("20260001"));
        QCOMPARE(table->item(0, 4)->text(), QStringLiteral("正常"));
        QVERIFY(summary->text().contains(QStringLiteral("本人预警等级：正常")));
    }
}

QTEST_MAIN(SessionAccessTests)
#include "tst_session_access.moc"
