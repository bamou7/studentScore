#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "dataexcel.h"
#include "updatechecker.h"
#include "user_session.h"

#include <QMainWindow>
#include <QString>

class DataStore;
class QAction;
class QLabel;
class QMenu;
class QTabWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

    // 启动入口：数据已在构造函数中加载，再弹出身份选择。
    bool selectInitialSession();
    // 以后可由 LoginDialog 在登录成功后调用；现在由 RoleSelectDialog 调用。
    void setSession(const UserSession &session);
    const UserSession &session() const;

public slots:
    void switchIdentity();
    void quitApplication();
    void checkForUpdatesSilently();

private:
    void createDataActions();
    void createSessionActions();
    void createHelpActions();
    void showUserGuide();
    void showImportFormatHelp(DataExcel::Kind kind);
    void showAboutDialog();
    void checkForUpdates(bool manual);
    void presentUpdateResult(const UpdateCheckResult &result, bool manual);
    void initializeData();
    void clearPages();
    void rebuildPages();
    void updateActionVisibility();
    void updateStatus();

    bool loadData();
    bool saveData(bool showSuccess);
    bool seedDemoData(QString *error);
    void handleDataChanged();

    DataStore *m_store = nullptr;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_identityLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QMenu *m_dataMenu = nullptr;
    QMenu *m_importMenu = nullptr;
    QMenu *m_exportMenu = nullptr;
    QMenu *m_helpMenu = nullptr;
    QMenu *m_importFormatHelpMenu = nullptr;
    QAction *m_dataEditSeparator = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_reloadAction = nullptr;
    QAction *m_importStudentsAction = nullptr;
    QAction *m_importCoursesAction = nullptr;
    QAction *m_importScoresAction = nullptr;
    QAction *m_exportStudentsAction = nullptr;
    QAction *m_exportCoursesAction = nullptr;
    QAction *m_exportScoresAction = nullptr;
    QAction *m_userGuideAction = nullptr;
    QAction *m_helpStudentsFormatAction = nullptr;
    QAction *m_helpCoursesFormatAction = nullptr;
    QAction *m_helpScoresFormatAction = nullptr;
    QAction *m_checkUpdatesAction = nullptr;
    QAction *m_aboutAction = nullptr;
    UpdateChecker *m_updateChecker = nullptr;
    QString m_dataPath;
    UserSession m_session;
    bool m_hasSession = false;
    bool m_suppressAutoSave = false;
};

#endif // MAINWINDOW_H
