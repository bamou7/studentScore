#include "appinfo.h"
#include "mainwindow.h"

#include <QApplication>
#include <QIcon>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app.ico")));
    QCoreApplication::setOrganizationName(QStringLiteral("studentScore"));
    QCoreApplication::setApplicationName(QStringLiteral("studentScore"));
    QCoreApplication::setApplicationVersion(AppInfo::version());

    MainWindow window;
    // 构造函数中已经加载数据；身份选择成功后主窗口才显示。
    if (!window.selectInitialSession()) {
        return 0;
    }
    window.show();
    // 延迟到事件循环启动后自动检查 GitHub Releases；失败或已是最新时保持安静。
    QTimer::singleShot(1500, &window, &MainWindow::checkForUpdatesSilently);
    return app.exec();
}
