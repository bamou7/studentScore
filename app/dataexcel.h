#ifndef DATAEXCEL_H
#define DATAEXCEL_H

#include <QString>

class DataStore;
class QWidget;
struct UserSession;

namespace DataExcel {

enum class Kind
{
    Students,
    Courses,
    Scores,
};

QString kindName(Kind kind);
QString formatHint(Kind kind);

// 与各页原有编辑权限保持一致；导出成绩允许学生导出本人数据。
bool canImport(const UserSession &session, Kind kind);
bool canExport(const UserSession &session, Kind kind);

// 显示带格式提示的导入窗口，选择 .xlsx 后自动识别表头并原子导入。
bool importInteractive(QWidget *parent,
                       DataStore *store,
                       const UserSession &session,
                       Kind kind);

// 显示保存对话框并导出 .xlsx；成绩导出先显示学生/课程筛选窗口。
bool exportInteractive(QWidget *parent,
                       DataStore *store,
                       const UserSession &session,
                       Kind kind);

} // namespace DataExcel

#endif // DATAEXCEL_H
