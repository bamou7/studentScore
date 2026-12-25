#include "mainwindow.h"

#include "appinfo.h"
#include "coursepage.h"
#include "dataexcel.h"
#include "datastore.h"
#include "helpcontent.h"
#include "permissions.h"
#include "querypage.h"
#include "roleselectdialog.h"
#include "scorepage.h"
#include "studentpage.h"
#include "warningpage.h"

#include <QAction>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>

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
    createHelpActions();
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
    m_dataEditSeparator = m_dataMenu->addSeparator();

    m_importMenu = m_dataMenu->addMenu(QStringLiteral("导入数据"));
    m_importMenu->setObjectName(QStringLiteral("importDataMenu"));
    m_exportMenu = m_dataMenu->addMenu(QStringLiteral("导出数据"));
    m_exportMenu->setObjectName(QStringLiteral("exportDataMenu"));

    auto addImportAction = [this](QMenu *menu,
                                  const QString &text,
                                  const QString &objectName,
                                  const QString &shortcut,
                                  DataExcel::Kind kind) {
        auto *action = new QAction(text, this);
        action->setObjectName(objectName);
        action->setShortcut(QKeySequence(shortcut));
        action->setToolTip(QStringLiteral("%1（%2）").arg(text, shortcut));
        connect(action, &QAction::triggered, this, [this, kind]() {
            DataExcel::importInteractive(this, m_store, m_session, kind);
        });
        menu->addAction(action);
        return action;
    };
    auto addExportAction = [this](QMenu *menu,
                                  const QString &text,
                                  const QString &objectName,
                                  const QString &shortcut,
                                  DataExcel::Kind kind) {
        auto *action = new QAction(text, this);
        action->setObjectName(objectName);
        action->setShortcut(QKeySequence(shortcut));
        action->setToolTip(QStringLiteral("%1（%2）").arg(text, shortcut));
        connect(action, &QAction::triggered, this, [this, kind]() {
            DataExcel::exportInteractive(this, m_store, m_session, kind);
        });
        menu->addAction(action);
        return action;
    };

    // 连续数字快捷键便于记忆：Ctrl+Alt+1/2/3 导入，Ctrl+Alt+4/5/6 导出。
    m_importStudentsAction = addImportAction(
        m_importMenu, QStringLiteral("导入学生"), QStringLiteral("importStudentsAction"),
        QStringLiteral("Ctrl+Alt+1"), DataExcel::Kind::Students);
    m_importCoursesAction = addImportAction(
        m_importMenu, QStringLiteral("导入课程"), QStringLiteral("importCoursesAction"),
        QStringLiteral("Ctrl+Alt+2"), DataExcel::Kind::Courses);
    m_importScoresAction = addImportAction(
        m_importMenu, QStringLiteral("导入成绩"), QStringLiteral("importScoresAction"),
        QStringLiteral("Ctrl+Alt+3"), DataExcel::Kind::Scores);
    m_exportStudentsAction = addExportAction(
        m_exportMenu, QStringLiteral("导出学生"), QStringLiteral("exportStudentsAction"),
        QStringLiteral("Ctrl+Alt+4"), DataExcel::Kind::Students);
    m_exportCoursesAction = addExportAction(
        m_exportMenu, QStringLiteral("导出课程"), QStringLiteral("exportCoursesAction"),
        QStringLiteral("Ctrl+Alt+5"), DataExcel::Kind::Courses);
    m_exportScoresAction = addExportAction(
        m_exportMenu, QStringLiteral("导出成绩"), QStringLiteral("exportScoresAction"),
        QStringLiteral("Ctrl+Alt+6"), DataExcel::Kind::Scores);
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

void MainWindow::createHelpActions()
{
    m_updateChecker = new UpdateChecker(this);
    m_helpMenu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    m_helpMenu->setObjectName(QStringLiteral("helpMenu"));

    m_userGuideAction = new QAction(QStringLiteral("使用说明"), this);
    m_userGuideAction->setObjectName(QStringLiteral("userGuideAction"));
    m_userGuideAction->setShortcut(QKeySequence(Qt::Key_F1));
    m_userGuideAction->setToolTip(QStringLiteral("打开软件使用说明（F1）"));
    connect(m_userGuideAction, &QAction::triggered,
            this, &MainWindow::showUserGuide);
    m_helpMenu->addAction(m_userGuideAction);

    m_importFormatHelpMenu =
        m_helpMenu->addMenu(QStringLiteral("导入格式说明"));
    m_importFormatHelpMenu->setObjectName(QStringLiteral("importFormatHelpMenu"));
    auto addFormatHelp = [this](const QString &text,
                                const QString &objectName,
                                DataExcel::Kind kind) {
        auto *action = new QAction(text, this);
        action->setObjectName(objectName);
        connect(action, &QAction::triggered, this, [this, kind]() {
            showImportFormatHelp(kind);
        });
        m_importFormatHelpMenu->addAction(action);
        return action;
    };
    m_helpStudentsFormatAction = addFormatHelp(
        QStringLiteral("学生信息格式"),
        QStringLiteral("helpStudentsFormatAction"),
        DataExcel::Kind::Students);
    m_helpCoursesFormatAction = addFormatHelp(
        QStringLiteral("课程信息格式"),
        QStringLiteral("helpCoursesFormatAction"),
        DataExcel::Kind::Courses);
    m_helpScoresFormatAction = addFormatHelp(
        QStringLiteral("成绩格式"),
        QStringLiteral("helpScoresFormatAction"),
        DataExcel::Kind::Scores);

    m_helpMenu->addSeparator();
    m_checkUpdatesAction = new QAction(QStringLiteral("检查更新…"), this);
    m_checkUpdatesAction->setObjectName(QStringLiteral("checkUpdatesAction"));
    m_checkUpdatesAction->setToolTip(
        QStringLiteral("从 GitHub Releases 检查最新版本"));
    connect(m_checkUpdatesAction, &QAction::triggered, this, [this]() {
        checkForUpdates(true);
    });
    m_helpMenu->addAction(m_checkUpdatesAction);

    m_aboutAction = new QAction(QStringLiteral("关于…"), this);
    m_aboutAction->setObjectName(QStringLiteral("aboutAction"));
    m_aboutAction->setToolTip(QStringLiteral("查看版本、作者和项目信息"));
    connect(m_aboutAction, &QAction::triggered,
            this, &MainWindow::showAboutDialog);
    m_helpMenu->addAction(m_aboutAction);
}

void MainWindow::showUserGuide()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("userGuideDialog"));
    dialog.setWindowTitle(QStringLiteral("使用说明"));
    dialog.resize(920, 700);

    auto *layout = new QVBoxLayout(&dialog);
    auto *browser = new QTextBrowser(&dialog);
    browser->setObjectName(QStringLiteral("helpBrowser"));
    browser->setOpenExternalLinks(true);
    browser->setHtml(HelpContent::userGuideHtml());
    layout->addWidget(browser);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->setObjectName(QStringLiteral("helpDialogButtonBox"));
    if (QPushButton *closeButton =
            buttons->button(QDialogButtonBox::Close)) {
        closeButton->setObjectName(QStringLiteral("helpDialogCloseButton"));
        closeButton->setText(QStringLiteral("关闭"));
    }
    connect(buttons, &QDialogButtonBox::rejected,
            &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::showImportFormatHelp(DataExcel::Kind kind)
{
    QString text = DataExcel::formatHint(kind);
    text += QStringLiteral(
        "\n\n自动识别：在前 20 行内查找表头，列顺序不限，"
        "可识别常见别名；多余列自动忽略。"
        "\n缺少必需列、同一字段重复、空行或数据无效时整批不导入，已有数据不会改变。");
    QMessageBox::information(
        this,
        QStringLiteral("导入%1格式").arg(DataExcel::kindName(kind)),
        text);
}

void MainWindow::showAboutDialog()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("aboutDialog"));
    dialog.setWindowTitle(QStringLiteral("关于"));
    dialog.setModal(true);
    dialog.setMinimumWidth(500);

    auto *layout = new QVBoxLayout(&dialog);
    auto *title = new QLabel(
        QStringLiteral("<h2 style='color:#1f4e78;'>%1</h2>").arg(AppInfo::productName()),
        &dialog);
    title->setTextFormat(Qt::RichText);
    layout->addWidget(title);

    auto *body = new QLabel(&dialog);
    body->setObjectName(QStringLiteral("aboutTextLabel"));
    body->setTextFormat(Qt::RichText);
    body->setWordWrap(true);
    body->setTextInteractionFlags(Qt::TextBrowserInteraction);
    body->setOpenExternalLinks(true);
    body->setText(QStringLiteral(
        "<p><b>版本：</b>v%1</p>"
        "<p><b>作者：</b><a href='%2'>%3</a><br>"
        "<b>项目主页：</b><a href='%4'>%4</a><br>"
        "<b>发布页面：</b><a href='%5'>%5</a></p>"
        "<p><b>功能：</b>学生、课程、成绩管理，学业预警，"
        "查询统计与 Excel 导入/导出。</p>"
        "<p><b>更新：</b>程序启动后会自动检查 GitHub 上的最新正式版，"
        "也可以在“帮助 → 检查更新…”中手动检查。检查只读取版本信息，"
        "不会自动下载或安装程序。</p>"
        "<p style='color:#666666;'>基于 Qt 6 构建；QXlsx（MIT）用于 .xlsx 读写。</p>")
        .arg(AppInfo::version().toHtmlEscaped(),
             AppInfo::authorUrl().toHtmlEscaped(),
             AppInfo::authorName().toHtmlEscaped(),
             AppInfo::repositoryUrl().toHtmlEscaped(),
             AppInfo::releasesUrl().toHtmlEscaped()));
    layout->addWidget(body);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    buttons->setObjectName(QStringLiteral("aboutDialogButtonBox"));
    if (QPushButton *closeButton =
            buttons->button(QDialogButtonBox::Close)) {
        closeButton->setObjectName(QStringLiteral("aboutDialogCloseButton"));
        closeButton->setText(QStringLiteral("关闭"));
    }
    connect(buttons, &QDialogButtonBox::rejected,
            &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void MainWindow::checkForUpdatesSilently()
{
    checkForUpdates(false);
}

void MainWindow::checkForUpdates(bool manual)
{
    if (!m_updateChecker) {
        m_updateChecker = new UpdateChecker(this);
    }
    if (m_updateChecker->isBusy()) {
        if (manual) {
            statusBar()->showMessage(QStringLiteral("正在检查更新，请稍候…"), 3000);
        }
        return;
    }
    if (m_checkUpdatesAction) {
        m_checkUpdatesAction->setEnabled(false);
    }
    if (manual) {
        statusBar()->showMessage(QStringLiteral("正在检查更新…"), 5000);
    }
    m_updateChecker->checkLatest([this, manual](const UpdateCheckResult &result) {
        if (m_checkUpdatesAction) {
            m_checkUpdatesAction->setEnabled(true);
        }
        if (manual) {
            statusBar()->showMessage(
                result.ok ? QStringLiteral("更新检查完成")
                          : QStringLiteral("更新检查失败"),
                3000);
        }
        presentUpdateResult(result, manual);
    });
}

void MainWindow::presentUpdateResult(const UpdateCheckResult &result,
                                     bool manual)
{
    if (!result.ok) {
        if (manual) {
            QMessageBox::warning(
                this, QStringLiteral("检查更新失败"),
                result.error.isEmpty()
                    ? QStringLiteral("暂时无法检查更新，请稍后重试。")
                    : result.error);
        }
        // 自动检查失败时保持安静，不打断正常使用。
        return;
    }
    if (!result.updateAvailable) {
        if (manual) {
            QMessageBox::information(
                this, QStringLiteral("检查更新"),
                QStringLiteral("当前已是最新版本（v%1）。").arg(AppInfo::version()));
        }
        return;
    }

    QString notes = result.releaseNotes.trimmed();
    if (notes.isEmpty()) {
        notes = QStringLiteral("本次发布没有附带更新说明。");
    } else if (notes.size() > 1200) {
        notes = notes.left(1200) + QStringLiteral("…");
    }
    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("发现新版本"));
    box.setIcon(QMessageBox::Information);
    box.setText(QStringLiteral("发现新版本 v%1（当前版本 v%2）")
                    .arg(result.latestVersion, AppInfo::version()));
    box.setInformativeText(QStringLiteral("更新说明：\n%1").arg(notes));
    QPushButton *openButton = box.addButton(
        QStringLiteral("打开发布页面"), QMessageBox::ActionRole);
    openButton->setObjectName(QStringLiteral("openReleasesButton"));
    box.addButton(QMessageBox::Close);
    box.setDefaultButton(openButton);
    box.exec();
    if (box.clickedButton() == openButton) {
        QDesktopServices::openUrl(QUrl(result.releasePageUrl.isEmpty()
                                           ? AppInfo::releasesUrl()
                                           : result.releasePageUrl));
    }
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
    if (m_dataEditSeparator) {
        m_dataEditSeparator->setVisible(canSave);
    }

    auto applyAction = [this](QAction *action,
                              DataExcel::Kind kind,
                              bool import) {
        if (!action) {
            return;
        }
        const bool allowed = m_hasSession
            && (import ? DataExcel::canImport(m_session, kind)
                       : DataExcel::canExport(m_session, kind));
        action->setVisible(allowed);
        action->setEnabled(allowed);
    };
    applyAction(m_importStudentsAction, DataExcel::Kind::Students, true);
    applyAction(m_importCoursesAction, DataExcel::Kind::Courses, true);
    applyAction(m_importScoresAction, DataExcel::Kind::Scores, true);
    applyAction(m_exportStudentsAction, DataExcel::Kind::Students, false);
    applyAction(m_exportCoursesAction, DataExcel::Kind::Courses, false);
    applyAction(m_exportScoresAction, DataExcel::Kind::Scores, false);

    if (m_importMenu) {
        const bool canImportAny = m_importStudentsAction->isVisible()
            || m_importCoursesAction->isVisible()
            || m_importScoresAction->isVisible();
        m_importMenu->menuAction()->setVisible(canImportAny);
        m_importMenu->menuAction()->setEnabled(canImportAny);
    }
    if (m_exportMenu) {
        const bool canExportAny = m_exportStudentsAction->isVisible()
            || m_exportCoursesAction->isVisible()
            || m_exportScoresAction->isVisible();
        m_exportMenu->menuAction()->setVisible(canExportAny);
        m_exportMenu->menuAction()->setEnabled(canExportAny);
    }
    if (m_dataMenu) {
        // 学生没有保存/导入权限，但仍可在“数据 → 导出数据 → 导出成绩”导出本人成绩。
        const bool canUseDataMenu = m_hasSession
            && (canSave || (m_exportMenu && m_exportMenu->menuAction()->isVisible()));
        m_dataMenu->menuAction()->setVisible(canUseDataMenu);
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
        // 张三的高等数学低于及格线、但加权平均仍高于预警线：单独一门不及格 → 黄色预警。
        && addDemoScore(QStringLiteral("20260001"), QStringLiteral("C002"),
                        60.0, 0.0, 50.0, 55.0)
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
