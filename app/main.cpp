#include "mainwindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app.ico")));
    QCoreApplication::setOrganizationName(QStringLiteral("studentScore"));
    QCoreApplication::setApplicationName(QStringLiteral("studentScore"));

    MainWindow window;
    // 构造函数中已经加载数据；身份选择成功后主窗口才显示。
    if (!window.selectInitialSession()) {
        return 0;
    }
    window.show();
    return app.exec();
}
