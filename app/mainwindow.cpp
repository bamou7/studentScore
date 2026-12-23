#include "mainwindow.h"

#include "coursepage.h"
#include "datastore.h"
#include "permissions.h"
#include "querypage.h"
#include "roleselectdialog.h"
#include "scorepage.h"
#include "studentpage.h"
#include "warningpage.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QStatusBar>
#include <QTabWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(QStringLiteral("学生成绩管理与学业预警系统"));
    resize(1100, 700);

    m_store = new DataStore(this);

    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("mainTabs"));
    setCentralWidget(m_tabs);

    m_identityLabel = new QLabel(this);
    m_identityLabel->setObjectName(QStringLiteral("identityLabel"));
    m_identityLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    statusBar()->addWidget(m_identityLabel);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("dataStatusLabel"));
    m_statusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    statusBar()->addWidget(m_statusLabel, 1);

    createDataActions();
    createSessionActions();
    initializeData();

    connect(m_store, &DataStore::changed,
            this, &MainWindow::handleDataChanged);
    updateActionVisibility();
    updateStatus();
}

MainWindow::~MainWindow()
{
    // 页面持有 m_session 的指针；先销毁页面，再销毁 session 成员。
    clearPages();
}

bool MainWindow::selectInitialSession()
{
    RoleSelectDialog dialog(m_store, this);
    if (m_hasSession) {
        dialog.setCurrentSession(m_session);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    setSession(dialog.session());
    return true;
}

void MainWindow::setSession(const UserSession &session)
{
    clearPages();
    m_session = session;
    m_hasSession = true;
    rebuildPages();
    updateActionVisibility();
    updateStatus();
}

const UserSession &MainWindow::session() const
{
    return m_session;
}

void MainWindow::switchIdentity()
{
    RoleSelectDialog dialog(m_store, this);
    if (m_hasSession) {
        dialog.setCurrentSession(m_session);
    }
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    setSession(dialog.session());
    statusBar()->showMessage(
        QStringLiteral("已切换身份：%1")
            .arg(Permissions::sessionDisplayText(m_session)), 4000);
}

void MainWindow::quitApplication()
{
    close();
}

void MainWindow::createDataActions()
{
    m_saveAction = new QAction(QStringLiteral("保存数据"), this);
    m_saveAction->setObjectName(QStringLiteral("saveDataAction"));
    m_saveAction->setShortcut(QKeySequence::Save);
    m_saveAction->setToolTip(QStringLiteral("保存当前数据（Ctrl+S）"));
    connect(m_saveAction, &QAction::triggered, this, [this]() {
        saveData(true);
    });

    m_reloadAction = new QAction(QStringLiteral("重新加载"), this);
    m_reloadAction->setObjectName(QStringLiteral("reloadDataAction"));
    m_reloadAction->setShortcut(QKeySequence(Qt::Key_F5));
    m_reloadAction->setToolTip(QStringLiteral("从数据文件重新加载（F5）"));
    connect(m_reloadAction, &QAction::triggered, this, [this]() {
        loadData();
    });

    m_dataMenu = menuBar()->addMenu(QStringLiteral("数据(&D)"));
    m_dataMenu->setObjectName(QStringLiteral("dataMenu"));
    m_dataMenu->addAction(m_saveAction);
    m_dataMenu->addAction(m_reloadAction);
}

void MainWindow::createSessionActions()
{
    auto *switchAction = new QAction(QStringLiteral("切换身份"), this);
    switchAction->setObjectName(QStringLiteral("switchIdentityAction"));
    switchAction->setToolTip(QStringLiteral("重新选择进入系统的身份"));
    connect(switchAction, &QAction::triggered,
            this, &MainWindow::switchIdentity);

    auto *quitAction = new QAction(QStringLiteral("退出"), this);
    quitAction->setObjectName(QStringLiteral("quitAction"));
    quitAction->setToolTip(QStringLiteral("退出程序"));
    connect(quitAction, &QAction::triggered,
            this, &MainWindow::quitApplication);

    QMenu *sessionMenu = menuBar()->addMenu(QStringLiteral("身份(&I)"));
    sessionMenu->setObjectName(QStringLiteral("sessionMenu"));
    sessionMenu->addAction(switchAction);
    sessionMenu->addAction(quitAction);
}

void MainWindow::initializeData()
{
    m_dataPath = QDir(QCoreApplication::applicationDirPath())
                     .filePath(QStringLiteral("data/student_scores.json"));
    const QString dataDirectory = QFileInfo(m_dataPath).absolutePath();
    if (!QDir().mkpath(dataDirectory)) {
        statusBar()->showMessage(
            QStringLiteral("无法创建数据目录：%1").arg(dataDirectory));
    }

    const bool fileExisted = QFileInfo::exists(m_dataPath);
    QString loadError;
    if (m_store->load(m_dataPath, &loadError)) {
        statusBar()->showMessage(QStringLiteral("已加载数据文件"), 4000);
        return;
    }

    QString seedError;
    if (!seedDemoData(&seedError)) {
        statusBar()->showMessage(
            QStringLiteral("示例数据初始化失败：%1").arg(seedError));
        return;
    }

    QString saveError;
    if (!m_store->save(m_dataPath, &saveError)) {
        statusBar()->showMessage(
            QStringLiteral("示例数据保存失败：%1").arg(saveError));
        return;
    }

    if (fileExisted) {
        statusBar()->showMessage(
            QStringLiteral("数据文件无法读取，已重建为示例数据"), 6000);
    } else {
        statusBar()->showMessage(
            QStringLiteral("未找到数据文件，已载入示例数据"), 6000);
    }
}

void MainWindow::clearPages()
{
    if (!m_tabs) {
        return;
    }
    while (m_tabs->count() > 0) {
        QWidget *page = m_tabs->widget(0);
        m_tabs->removeTab(0);
        delete page;
    }
}

void MainWindow::rebuildPages()
{
    if (!m_tabs) {
        return;
    }
    clearPages();
    if (!m_hasSession) {
        return;
    }

    if (Permissions::canViewPage(m_session, Permissions::Page::Students)) {
        m_tabs->addTab(new StudentPage(m_store, m_session),
                       QStringLiteral("学生管理"));
    }
    if (Permissions::canViewPage(m_session, Permissions::Page::Courses)) {
        m_tabs->addTab(new CoursePage(m_store, m_session),
                       QStringLiteral("课程管理"));
    }
    if (Permissions::canViewPage(m_session, Permissions::Page::Scores)) {
        m_tabs->addTab(new ScorePage(m_store, m_session),
                       QStringLiteral("成绩录入"));
    }
    if (Permissions::canViewPage(m_session, Permissions::Page::Query)) {
        m_tabs->addTab(new QueryPage(m_store, m_session),
                       Permissions::isOwnDataOnly(m_session)
                           ? QStringLiteral("我的成绩")
                           : QStringLiteral("查询统计"));
    }
    if (Permissions::canViewPage(m_session, Permissions::Page::Warning)) {
        m_tabs->addTab(new WarningPage(m_store, m_session),
                       Permissions::isOwnDataOnly(m_session)
                           ? QStringLiteral("我的预警")
                           : QStringLiteral("学业预警"));
    }
    if (m_tabs->count() > 0) {
        m_tabs->setCurrentIndex(0);
    }
}

void MainWindow::updateActionVisibility()
{
    const bool canSave = m_hasSession && Permissions::canSaveData(m_session);
    if (m_saveAction) {
        m_saveAction->setVisible(canSave);
    }
    if (m_reloadAction) {
        m_reloadAction->setVisible(canSave);
    }
    if (m_dataMenu) {
        m_dataMenu->menuAction()->setVisible(canSave);
    }
}

bool MainWindow::loadData()
{
    QString error;
    m_suppressAutoSave = true;
    const bool loaded = m_store->load(m_dataPath, &error);
    m_suppressAutoSave = false;

    if (!loaded) {
        QMessageBox::warning(
            this,
            QStringLiteral("加载失败"),
            QStringLiteral("无法加载数据文件：\n%1").arg(error));
        return false;
    }

    updateStatus();
    statusBar()->showMessage(QStringLiteral("数据已重新加载"), 3000);
    return true;
}

bool MainWindow::saveData(bool showSuccess)
{
    QString error;
    if (!m_store->save(m_dataPath, &error)) {
        statusBar()->showMessage(
            QStringLiteral("保存失败：%1").arg(error), 10000);
        if (showSuccess) {
            QMessageBox::warning(
                this,
                QStringLiteral("保存失败"),
                QStringLiteral("无法保存数据文件：\n%1").arg(error));
        }
        return false;
    }

    if (showSuccess) {
        statusBar()->showMessage(QStringLiteral("数据已保存"), 3000);
    }
    return true;
}

bool MainWindow::seedDemoData(QString *error)
{
    if (error) {
        error->clear();
    }

    Student student;
    student.id = QStringLiteral("20260001");
    student.name = QStringLiteral("张三");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    if (!m_store->addStudent(student, error)) {
        return false;
    }

    student.id = QStringLiteral("20260002");
    student.name = QStringLiteral("李四");
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    if (!m_store->addStudent(student, error)) {
        return false;
    }

    student.id = QStringLiteral("20260003");
    student.name = QStringLiteral("王五");
    student.className = QStringLiteral("软工2401");
    student.major = QStringLiteral("软件工程");
    if (!m_store->addStudent(student, error)) {
        return false;
    }

    Course course;
    course.id = QStringLiteral("C001");
    course.name = QStringLiteral("C++程序设计");
    course.credit = 4.0;
    course.usualWeight = 20.0;
    course.labWeight = 20.0;
    course.midtermWeight = 20.0;
    course.finalWeight = 40.0;
    if (!m_store->addCourse(course, error)) {
        return false;
    }

    course.id = QStringLiteral("C002");
    course.name = QStringLiteral("高等数学");
    course.credit = 3.0;
    course.usualWeight = 30.0;
    course.labWeight = 0.0;
    course.midtermWeight = 20.0;
    course.finalWeight = 50.0;
    if (!m_store->addCourse(course, error)) {
        return false;
    }

    auto addDemoScore = [this, error](const QString &studentId,
                                      const QString &courseId,
                                      double usual,
                                      double lab,
                                      double midterm,
                                      double finalExam) {
        ScoreRecord score;
        score.studentId = studentId;
        score.courseId = courseId;
        score.usual = usual;
        score.lab = lab;
        score.midterm = midterm;
        score.finalExam = finalExam;
        return m_store->setScore(score, error);
    };

    return addDemoScore(QStringLiteral("20260001"), QStringLiteral("C001"),
                        80.0, 85.0, 70.0, 90.0)
        && addDemoScore(QStringLiteral("20260001"), QStringLiteral("C002"),
                        75.0, 0.0, 65.0, 78.0)
        && addDemoScore(QStringLiteral("20260002"), QStringLiteral("C001"),
                        70.0, 60.0, 55.0, 65.0)
        && addDemoScore(QStringLiteral("20260002"), QStringLiteral("C002"),
                        40.0, 0.0, 35.0, 45.0)
        && addDemoScore(QStringLiteral("20260003"), QStringLiteral("C001"),
                        55.0, 50.0, 45.0, 40.0)
        && addDemoScore(QStringLiteral("20260003"), QStringLiteral("C002"),
                        50.0, 0.0, 48.0, 42.0);
}

void MainWindow::handleDataChanged()
{
    updateStatus();
    if (!m_suppressAutoSave) {
        saveData(false);
    }
}

void MainWindow::updateStatus()
{
    if (!m_identityLabel || !m_statusLabel || !m_store) {
        return;
    }

    if (!m_hasSession) {
        m_identityLabel->setText(QStringLiteral("未选择身份"));
        m_statusLabel->clear();
        setWindowTitle(QStringLiteral("学生成绩管理与学业预警系统"));
        return;
    }

    m_identityLabel->setText(
        QStringLiteral("当前身份：%1")
            .arg(Permissions::sessionDisplayText(m_session)));
    setWindowTitle(QStringLiteral("学生成绩管理与学业预警系统 - %1")
                       .arg(Permissions::sessionDisplayText(m_session)));

    if (!Permissions::canViewAllData(m_session)) {
        m_statusLabel->setText(QStringLiteral("仅本人数据　|　全部只读"));
        m_statusLabel->setToolTip(QString());
        return;
    }

    const QString status = QStringLiteral("学生：%1　|　课程：%2　|　成绩：%3")
        .arg(static_cast<int>(m_store->students().size()))
        .arg(static_cast<int>(m_store->courses().size()))
        .arg(static_cast<int>(m_store->scores().size()));
    m_statusLabel->setText(status);
    m_statusLabel->setToolTip(QString());
}
