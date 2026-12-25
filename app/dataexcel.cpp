#include "dataexcel.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <xlsxcell.h>
#include <xlsxcellrange.h>
#include <xlsxdocument.h>
#include <xlsxformat.h>
#include <xlsxworksheet.h>
#include <xlsxzipreader_p.h>
#include <xlsxzipwriter_p.h>

#include <QColor>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QVBoxLayout>

#include <cmath>
#include <memory>

namespace {

using DataExcel::Kind;

struct FieldSpec
{
    QString name;
    QStringList aliases;
};

QVector<FieldSpec> schemaFields(Kind kind)
{
    if (kind == Kind::Students) {
        return {
            { QStringLiteral("学号"),
              { QStringLiteral("学号"), QStringLiteral("学生学号"),
                QStringLiteral("学生编号") } },
            { QStringLiteral("姓名"),
              { QStringLiteral("姓名"), QStringLiteral("学生姓名") } },
            { QStringLiteral("班级"),
              { QStringLiteral("班级"), QStringLiteral("行政班"),
                QStringLiteral("所在班级"), QStringLiteral("班级名称") } },
            { QStringLiteral("专业"),
              { QStringLiteral("专业"), QStringLiteral("专业名称"),
                QStringLiteral("所学专业") } },
        };
    }
    if (kind == Kind::Courses) {
        return {
            { QStringLiteral("课程号"),
              { QStringLiteral("课程号"), QStringLiteral("课程编号"),
                QStringLiteral("课程代码"), QStringLiteral("课程id") } },
            { QStringLiteral("课程名"),
              { QStringLiteral("课程名"), QStringLiteral("课程名称") } },
            { QStringLiteral("学分"),
              { QStringLiteral("学分") } },
            { QStringLiteral("平时权重"),
              { QStringLiteral("平时权重"), QStringLiteral("平时成绩权重"),
                QStringLiteral("平时分权重") } },
            { QStringLiteral("实验权重"),
              { QStringLiteral("实验权重"), QStringLiteral("实验成绩权重"),
                QStringLiteral("实验分权重") } },
            { QStringLiteral("期中权重"),
              { QStringLiteral("期中权重"), QStringLiteral("期中成绩权重"),
                QStringLiteral("期中分权重") } },
            { QStringLiteral("期末权重"),
              { QStringLiteral("期末权重"), QStringLiteral("期末成绩权重"),
                QStringLiteral("期末分权重") } },
        };
    }
    return {
        { QStringLiteral("学号"),
          { QStringLiteral("学号"), QStringLiteral("学生学号"),
            QStringLiteral("学生编号") } },
        { QStringLiteral("姓名"),
          { QStringLiteral("姓名"), QStringLiteral("学生姓名") } },
        { QStringLiteral("课程号"),
          { QStringLiteral("课程号"), QStringLiteral("课程编号"),
            QStringLiteral("课程代码"), QStringLiteral("课程id") } },
        { QStringLiteral("课程名"),
          { QStringLiteral("课程名"), QStringLiteral("课程名称") } },
        { QStringLiteral("平时"),
          { QStringLiteral("平时"), QStringLiteral("平时成绩"),
            QStringLiteral("平时分") } },
        { QStringLiteral("实验"),
          { QStringLiteral("实验"), QStringLiteral("实验成绩"),
            QStringLiteral("实验分") } },
        { QStringLiteral("期中"),
          { QStringLiteral("期中"), QStringLiteral("期中成绩"),
            QStringLiteral("期中分") } },
        { QStringLiteral("期末"),
          { QStringLiteral("期末"), QStringLiteral("期末成绩"),
            QStringLiteral("期末分") } },
        { QStringLiteral("总评"),
          { QStringLiteral("总评"), QStringLiteral("总评成绩"),
            QStringLiteral("总成绩"), QStringLiteral("综合成绩"),
            QStringLiteral("总评分") } },
    };
}

QString normalizedHeader(QString text)
{
    text = text.normalized(QString::NormalizationForm_KC).trimmed();
    text.remove(QRegularExpression(QStringLiteral("\\s+")));
    while (text.startsWith(QLatin1Char('*'))) {
        text.remove(0, 1);
    }
    while (text.endsWith(QLatin1Char(':'))
           || text.endsWith(QChar(0xFF1A))) {
        text.chop(1);
    }
    while (text.endsWith(QLatin1Char('*'))) {
        text.chop(1);
    }
    static const QRegularExpression trailingNote(
        QStringLiteral("\\((?:%|必填|必填项|百分制|100分制)\\)$"));
    while (text.contains(trailingNote)) {
        text.remove(trailingNote.match(text).capturedStart(),
                    trailingNote.match(text).capturedLength());
    }
    return text.toCaseFolded();
}

int fieldIndexForHeader(const QString &header,
                        const QVector<FieldSpec> &fields)
{
    const QString normalized = normalizedHeader(header);
    if (normalized.isEmpty()) {
        return -1;
    }
    for (int index = 0; index < fields.size(); ++index) {
        for (const QString &alias : fields.at(index).aliases) {
            if (normalizedHeader(alias) == normalized) {
                return index;
            }
        }
    }
    return -1;
}

QString excelColumnName(int column)
{
    QString name;
    while (column > 0) {
        const int remainder = (column - 1) % 26;
        name.prepend(QChar(QLatin1Char('A').unicode() + remainder));
        column = (column - 1) / 26;
    }
    return name;
}

QString numberToText(double number)
{
    if (!std::isfinite(number)) {
        return QString();
    }
    if (std::floor(number) == number && std::fabs(number) < 1e15) {
        return QString::number(static_cast<qlonglong>(number));
    }
    return QString::number(number, 'g', 15);
}

QString displayCellText(const QVariant &value)
{
    if (!value.isValid() || value.isNull()) {
        return QString();
    }
    switch (value.typeId()) {
    case QMetaType::QString:
        return value.toString().trimmed();
    case QMetaType::Double:
    case QMetaType::Float:
        return numberToText(value.toDouble());
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        return value.toString().trimmed();
    case QMetaType::Bool:
        return value.toBool() ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
    default:
        return value.toString().trimmed();
    }
}

QString cellText(QXlsx::Worksheet *sheet, int row, int column)
{
    if (!sheet) {
        return QString();
    }
    const std::shared_ptr<QXlsx::Cell> cell = sheet->cellAt(row, column);
    if (!cell) {
        return QString();
    }
    return displayCellText(cell->readValue());
}

bool cellIsBlank(QXlsx::Worksheet *sheet, int row, int column)
{
    if (!sheet) {
        return true;
    }
    const std::shared_ptr<QXlsx::Cell> cell = sheet->cellAt(row, column);
    if (!cell) {
        return true;
    }
    if (cell->cellType() == QXlsx::Cell::ErrorType) {
        return false;
    }
    const QVariant value = cell->readValue();
    if (!value.isValid() || value.isNull()) {
        return true;
    }
    if (value.typeId() == QMetaType::QString) {
        return value.toString().trimmed().isEmpty();
    }
    return false;
}

bool readTextCell(QXlsx::Worksheet *sheet, int row, int column,
                  QString *text, QString *reason)
{
    text->clear();
    if (!sheet) {
        return true;
    }
    const std::shared_ptr<QXlsx::Cell> cell = sheet->cellAt(row, column);
    if (!cell) {
        return true;
    }
    if (cell->cellType() == QXlsx::Cell::ErrorType) {
        *reason = QStringLiteral("单元格为错误值");
        return false;
    }
    const QVariant value = cell->readValue();
    if (!value.isValid() || value.isNull()) {
        return true;
    }
    switch (value.typeId()) {
    case QMetaType::QString:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        *text = value.toString().trimmed();
        return true;
    case QMetaType::Double:
    case QMetaType::Float:
        *text = numberToText(value.toDouble());
        if (text->isEmpty()) {
            *reason = QStringLiteral("不是有效的文本或数字");
            return false;
        }
        return true;
    case QMetaType::Bool:
        *reason = QStringLiteral("不能为布尔值");
        return false;
    case QMetaType::QDate:
    case QMetaType::QTime:
    case QMetaType::QDateTime:
        *reason = QStringLiteral("不能为日期或时间");
        return false;
    default:
        *reason = QStringLiteral("必须为文本或数字");
        return false;
    }
}

bool readNumberCell(QXlsx::Worksheet *sheet, int row, int column,
                    double *number, QString *reason)
{
    if (!sheet) {
        *reason = QStringLiteral("为空");
        return false;
    }
    const std::shared_ptr<QXlsx::Cell> cell = sheet->cellAt(row, column);
    if (!cell) {
        *reason = QStringLiteral("为空");
        return false;
    }
    if (cell->cellType() == QXlsx::Cell::ErrorType) {
        *reason = QStringLiteral("单元格为错误值");
        return false;
    }
    const QVariant value = cell->readValue();
    if (!value.isValid() || value.isNull()) {
        *reason = QStringLiteral("为空");
        return false;
    }

    bool ok = false;
    double parsed = 0.0;
    switch (value.typeId()) {
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
        parsed = value.toDouble(&ok);
        break;
    case QMetaType::QString: {
        const QString text = value.toString().trimmed();
        if (text.isEmpty()) {
            *reason = QStringLiteral("为空");
            return false;
        }
        parsed = text.toDouble(&ok);
        break;
    }
    default:
        *reason = QStringLiteral("不是有效数字");
        return false;
    }
    if (!ok || !std::isfinite(parsed)) {
        *reason = QStringLiteral("不是有效数字");
        return false;
    }
    *number = parsed;
    return true;
}

struct Layout
{
    int headerRow = -1;
    QVector<int> columns;
    QVector<QString> actualHeaders;
};

struct HeaderScan
{
    bool complete = false;
    Layout layout;
    Layout best;
    int bestCount = -1;
};

HeaderScan scanHeader(QXlsx::Worksheet *sheet,
                      const QVector<FieldSpec> &fields)
{
    HeaderScan result;
    if (!sheet) {
        return result;
    }
    const QXlsx::CellRange range = sheet->dimension();
    if (!range.isValid() || range.lastRow() < 1 || range.lastColumn() < 1) {
        return result;
    }

    const int lastRow = qMin(range.lastRow(), 20);
    const int lastColumn = range.lastColumn();
    for (int row = 1; row <= lastRow; ++row) {
        Layout candidate;
        candidate.headerRow = row;
        candidate.columns.fill(-1, fields.size());
        candidate.actualHeaders.fill(QString(), fields.size());
        bool duplicate = false;
        int mapped = 0;
        for (int column = 1; column <= lastColumn; ++column) {
            const QString raw = cellText(sheet, row, column);
            if (raw.trimmed().isEmpty()) {
                continue;
            }
            const int index = fieldIndexForHeader(raw, fields);
            if (index < 0) {
                continue;
            }
            if (candidate.columns.at(index) >= 0) {
                duplicate = true;
                continue;
            }
            candidate.columns[index] = column;
            candidate.actualHeaders[index] = raw.trimmed();
            ++mapped;
        }
        if (!duplicate && mapped == fields.size()) {
            result.complete = true;
            result.layout = candidate;
            return result;
        }
        if (!duplicate && mapped > result.bestCount) {
            result.bestCount = mapped;
            result.best = candidate;
        }
    }
    return result;
}

QString expectedHeadersText(const QVector<FieldSpec> &fields)
{
    QStringList names;
    for (const FieldSpec &field : fields) {
        names.append(field.name);
    }
    return names.join(QStringLiteral(" | "));
}

QString fieldReference(const Layout &layout,
                       const QVector<FieldSpec> &fields,
                       int index)
{
    const QString actual = layout.actualHeaders.value(index, fields.at(index).name);
    const int column = layout.columns.value(index, -1);
    if (column < 1) {
        return QStringLiteral("“%1”").arg(actual);
    }
    return QStringLiteral("“%1”（%2列）").arg(actual, excelColumnName(column));
}

QString fieldError(int row,
                   const Layout &layout,
                   const QVector<FieldSpec> &fields,
                   int index,
                   const QString &reason)
{
    return QStringLiteral("第 %1 行，%2：%3")
        .arg(row)
        .arg(fieldReference(layout, fields, index))
        .arg(reason);
}

bool locateHeader(QXlsx::Worksheet *sheet,
                  Kind kind,
                  Layout *layout,
                  QString *error)
{
    const QVector<FieldSpec> fields = schemaFields(kind);
    const HeaderScan scan = scanHeader(sheet, fields);
    if (scan.complete) {
        *layout = scan.layout;
        return true;
    }

    QString message;
    if (scan.bestCount > 0) {
        QStringList missing;
        for (int index = 0; index < fields.size(); ++index) {
            if (scan.best.columns.value(index, -1) < 0) {
                missing.append(QStringLiteral("“%1”").arg(fields.at(index).name));
            }
        }
        message = QStringLiteral(
                      "未能自动识别完整表头（已检查前 20 行）。第 %1 行最接近，"
                      "缺少列：%2。\n期望包含以下列（列顺序不限，可识别常见别名）：%3")
                      .arg(scan.best.headerRow)
                      .arg(missing.join(QStringLiteral("、")))
                      .arg(expectedHeadersText(fields));
    } else {
        message = QStringLiteral(
                      "未能自动识别表头。\n请确认前 20 行内有一行表头，包含以下列（列顺序不限，可识别常见别名）：%1")
                      .arg(expectedHeadersText(fields));
    }

    // 如果用户选错了导入类型，但表头完整符合另一种类型，给出明确提示。
    for (Kind other : { Kind::Students, Kind::Courses, Kind::Scores }) {
        if (other == kind) {
            continue;
        }
        if (scanHeader(sheet, schemaFields(other)).complete) {
            message += QStringLiteral(
                           "\n检测到该工作簿的表头更符合“%1”格式，请改用“导入%1数据”。")
                           .arg(DataExcel::kindName(other));
            break;
        }
    }
    *error = message;
    return false;
}

std::unique_ptr<QXlsx::Document> openWorkbook(const QString &filePath,
                                              QXlsx::Worksheet **sheet,
                                              QString *error)
{
    *sheet = nullptr;
    const QFileInfo info(filePath);
    if (info.suffix().compare(QStringLiteral("xlsx"), Qt::CaseInsensitive) != 0) {
        *error = QStringLiteral("仅支持 Excel 工作簿（.xlsx）文件。");
        return nullptr;
    }
    if (!info.exists() || !info.isFile()) {
        *error = QStringLiteral("所选文件不存在或无法读取：%1")
                     .arg(QDir::toNativeSeparators(filePath));
        return nullptr;
    }

    auto document = std::make_unique<QXlsx::Document>(filePath);
    if (!document->isLoadPackage()) {
        *error = QStringLiteral(
            "无法读取 Excel 文件：文件损坏、已加密或不是有效的 .xlsx 工作簿。");
        return nullptr;
    }
    if (document->sheetNames().isEmpty()) {
        *error = QStringLiteral("Excel 工作簿为空，没有可读取的工作表。");
        return nullptr;
    }
    if (!document->selectSheet(0) || !document->currentWorksheet()) {
        *error = QStringLiteral("无法读取第一张工作表：工作表为空或类型不受支持。");
        return nullptr;
    }
    *sheet = document->currentWorksheet();
    const QXlsx::CellRange range = (*sheet)->dimension();
    if (!range.isValid() || range.lastRow() < 1 || range.lastColumn() < 1) {
        *error = QStringLiteral("Excel 第一张工作表为空：没有表头和数据行。");
        return nullptr;
    }
    return document;
}

bool importStudentsFile(DataStore *store,
                        const QString &filePath,
                        int *inserted,
                        int *updated,
                        QString *error)
{
    if (error) {
        error->clear();
    }
    QXlsx::Worksheet *sheet = nullptr;
    const std::unique_ptr<QXlsx::Document> document =
        openWorkbook(filePath, &sheet, error);
    if (!document) {
        return false;
    }
    const QVector<FieldSpec> fields = schemaFields(Kind::Students);
    Layout layout;
    if (!locateHeader(sheet, Kind::Students, &layout, error)) {
        return false;
    }

    const int lastRow = sheet->dimension().lastRow();
    if (lastRow <= layout.headerRow) {
        *error = QStringLiteral("没有数据行：表头下方每行应为 1 名学生，所有列均必填。");
        return false;
    }

    std::vector<Student> records;
    for (int row = layout.headerRow + 1; row <= lastRow; ++row) {
        bool allBlank = true;
        for (int index = 0; index < fields.size(); ++index) {
            if (!cellIsBlank(sheet, row, layout.columns.at(index))) {
                allBlank = false;
                break;
            }
        }
        if (allBlank) {
            *error = QStringLiteral("第 %1 行：整行为空（空白数据行），每行学生数据均必填。")
                         .arg(row);
            return false;
        }

        QString texts[4];
        for (int index = 0; index < fields.size(); ++index) {
            QString reason;
            if (!readTextCell(sheet, row, layout.columns.at(index),
                              &texts[index], &reason)) {
                *error = fieldError(row, layout, fields, index, reason);
                return false;
            }
            if (texts[index].trimmed().isEmpty()) {
                *error = fieldError(row, layout, fields, index,
                                    QStringLiteral("不能为空（必须填写）"));
                return false;
            }
            texts[index] = texts[index].trimmed();
        }

        Student student;
        student.id = texts[0];
        student.name = texts[1];
        student.className = texts[2];
        student.major = texts[3];
        records.push_back(student);
    }

    int localInserted = 0;
    int localUpdated = 0;
    int errorIndex = -1;
    QString importError;
    if (!store->importStudents(records, &localInserted, &localUpdated,
                               &errorIndex, &importError)) {
        QString message = importError.isEmpty()
            ? QStringLiteral("导入学生失败。")
            : importError;
        if (errorIndex >= 0) {
            const int row = layout.headerRow + 1 + errorIndex;
            message = QStringLiteral("第 %1 行：%2").arg(row).arg(message);
        }
        *error = message;
        return false;
    }
    if (inserted) {
        *inserted = localInserted;
    }
    if (updated) {
        *updated = localUpdated;
    }
    return true;
}

bool importCoursesFile(DataStore *store,
                       const QString &filePath,
                       int *inserted,
                       int *updated,
                       QString *error)
{
    if (error) {
        error->clear();
    }
    QXlsx::Worksheet *sheet = nullptr;
    const std::unique_ptr<QXlsx::Document> document =
        openWorkbook(filePath, &sheet, error);
    if (!document) {
        return false;
    }
    const QVector<FieldSpec> fields = schemaFields(Kind::Courses);
    Layout layout;
    if (!locateHeader(sheet, Kind::Courses, &layout, error)) {
        return false;
    }

    const int lastRow = sheet->dimension().lastRow();
    if (lastRow <= layout.headerRow) {
        *error = QStringLiteral("没有数据行：表头下方每行应为 1 门课程，所有列均必填。");
        return false;
    }

    std::vector<Course> records;
    for (int row = layout.headerRow + 1; row <= lastRow; ++row) {
        bool allBlank = true;
        for (int index = 0; index < fields.size(); ++index) {
            if (!cellIsBlank(sheet, row, layout.columns.at(index))) {
                allBlank = false;
                break;
            }
        }
        if (allBlank) {
            *error = QStringLiteral("第 %1 行：整行为空（空白数据行），每行课程数据均必填。")
                         .arg(row);
            return false;
        }

        Course course;
        for (int index = 0; index < 2; ++index) {
            QString text;
            QString reason;
            if (!readTextCell(sheet, row, layout.columns.at(index),
                              &text, &reason)) {
                *error = fieldError(row, layout, fields, index, reason);
                return false;
            }
            if (text.trimmed().isEmpty()) {
                *error = fieldError(row, layout, fields, index,
                                    QStringLiteral("不能为空（必须填写）"));
                return false;
            }
            if (index == 0) {
                course.id = text.trimmed();
            } else {
                course.name = text.trimmed();
            }
        }

        double values[5] = { 0.0, 0.0, 0.0, 0.0, 0.0 };
        for (int index = 2; index < fields.size(); ++index) {
            QString reason;
            if (!readNumberCell(sheet, row, layout.columns.at(index),
                                &values[index - 2], &reason)) {
                *error = fieldError(
                    row, layout, fields, index,
                    reason == QStringLiteral("为空")
                        ? QStringLiteral("不能为空（必须填写）")
                        : reason + QStringLiteral("（必须填写有效数字，不带百分号）"));
                return false;
            }
        }
        course.credit = values[0];
        course.usualWeight = values[1];
        course.labWeight = values[2];
        course.midtermWeight = values[3];
        course.finalWeight = values[4];

        if (course.credit <= 0.0) {
            *error = fieldError(row, layout, fields, 2,
                                QStringLiteral("学分必须大于 0"));
            return false;
        }
        const double weights[4] = {
            course.usualWeight, course.labWeight,
            course.midtermWeight, course.finalWeight,
        };
        for (int i = 0; i < 4; ++i) {
            if (weights[i] < 0.0 || weights[i] > 100.0) {
                *error = fieldError(row, layout, fields, 3 + i,
                                    QStringLiteral("权重必须在 0–100 之间"));
                return false;
            }
        }
        const double sum = course.usualWeight + course.labWeight
            + course.midtermWeight + course.finalWeight;
        if (std::fabs(sum - 100.0) > 0.01) {
            *error = QStringLiteral(
                         "第 %1 行，平时权重/实验权重/期中权重/期末权重："
                         "四项权重合计必须为 100（当前合计 %2）")
                         .arg(row)
                         .arg(QString::number(sum, 'f', 2));
            return false;
        }
        records.push_back(course);
    }

    int localInserted = 0;
    int localUpdated = 0;
    int errorIndex = -1;
    QString importError;
    if (!store->importCourses(records, &localInserted, &localUpdated,
                              &errorIndex, &importError)) {
        QString message = importError.isEmpty()
            ? QStringLiteral("导入课程失败。")
            : importError;
        if (errorIndex >= 0) {
            const int row = layout.headerRow + 1 + errorIndex;
            message = QStringLiteral("第 %1 行：%2").arg(row).arg(message);
        }
        *error = message;
        return false;
    }
    if (inserted) {
        *inserted = localInserted;
    }
    if (updated) {
        *updated = localUpdated;
    }
    return true;
}

bool importScoresFile(DataStore *store,
                      const QString &filePath,
                      int *inserted,
                      int *updated,
                      QString *error)
{
    if (error) {
        error->clear();
    }
    QXlsx::Worksheet *sheet = nullptr;
    const std::unique_ptr<QXlsx::Document> document =
        openWorkbook(filePath, &sheet, error);
    if (!document) {
        return false;
    }
    const QVector<FieldSpec> fields = schemaFields(Kind::Scores);
    Layout layout;
    if (!locateHeader(sheet, Kind::Scores, &layout, error)) {
        return false;
    }

    const int lastRow = sheet->dimension().lastRow();
    if (lastRow <= layout.headerRow) {
        *error = QStringLiteral("没有数据行：表头下方每行应为 1 条成绩记录，9 列均必填。");
        return false;
    }

    std::vector<ScoreRecord> records;
    for (int row = layout.headerRow + 1; row <= lastRow; ++row) {
        bool allBlank = true;
        for (int index = 0; index < fields.size(); ++index) {
            if (!cellIsBlank(sheet, row, layout.columns.at(index))) {
                allBlank = false;
                break;
            }
        }
        if (allBlank) {
            *error = QStringLiteral("第 %1 行：整行为空（空白数据行），每行成绩数据均必填。")
                         .arg(row);
            return false;
        }

        QString texts[9];
        for (int index = 0; index < fields.size(); ++index) {
            QString reason;
            if (!readTextCell(sheet, row, layout.columns.at(index),
                              &texts[index], &reason)) {
                *error = fieldError(row, layout, fields, index, reason);
                return false;
            }
            if (texts[index].trimmed().isEmpty()) {
                *error = fieldError(row, layout, fields, index,
                                    QStringLiteral("不能为空（必须填写）"));
                return false;
            }
            texts[index] = texts[index].trimmed();
        }

        const QString studentId = texts[0];
        const QString studentName = texts[1];
        const QString courseId = texts[2];
        const QString courseName = texts[3];
        const Student *student = store->findStudent(studentId);
        if (!student) {
            *error = fieldError(
                row, layout, fields, 0,
                QStringLiteral("学号“%1”不存在，请先录入学生（导入不会自动创建）")
                    .arg(studentId));
            return false;
        }
        const Course *course = store->findCourse(courseId);
        if (!course) {
            *error = fieldError(
                row, layout, fields, 2,
                QStringLiteral("课程号“%1”不存在，请先录入课程（导入不会自动创建）")
                    .arg(courseId));
            return false;
        }
        if (studentName != student->name) {
            *error = fieldError(
                row, layout, fields, 1,
                QStringLiteral("姓名“%1”与学号“%2”对应的学生姓名“%3”不一致")
                    .arg(studentName, studentId, student->name));
            return false;
        }
        if (courseName != course->name) {
            *error = fieldError(
                row, layout, fields, 3,
                QStringLiteral("课程名“%1”与课程号“%2”对应的课程名“%3”不一致")
                    .arg(courseName, courseId, course->name));
            return false;
        }

        ScoreRecord record;
        record.studentId = studentId;
        record.courseId = courseId;
        double *targets[] = {
            &record.usual, &record.lab, &record.midterm, &record.finalExam,
        };
        for (int offset = 0; offset < 4; ++offset) {
            const int index = 4 + offset;
            double value = 0.0;
            QString reason;
            if (!readNumberCell(sheet, row, layout.columns.at(index),
                                &value, &reason)) {
                *error = fieldError(
                    row, layout, fields, index,
                    reason == QStringLiteral("为空")
                        ? QStringLiteral("不能为空（成绩必须为 0–100 的数值）")
                        : reason + QStringLiteral("（成绩必须为 0–100 的数值）"));
                return false;
            }
            if (value < 0.0 || value > 100.0) {
                *error = fieldError(
                    row, layout, fields, index,
                    QStringLiteral("成绩必须在 0–100 之间（当前为 %1）")
                        .arg(numberToText(value)));
                return false;
            }
            *targets[offset] = value;
        }

        double fileTotal = 0.0;
        QString totalReason;
        if (!readNumberCell(sheet, row, layout.columns.at(8),
                            &fileTotal, &totalReason)) {
            *error = fieldError(
                row, layout, fields, 8,
                totalReason == QStringLiteral("为空")
                    ? QStringLiteral("不能为空（总评必须为数值）")
                    : totalReason + QStringLiteral("（总评必须为数值）"));
            return false;
        }
        const QString expectedText =
            QString::number(store->totalScore(record), 'f', 2);
        const QString fileText = QString::number(fileTotal, 'f', 2);
        if (expectedText != fileText) {
            *error = fieldError(
                row, layout, fields, 8,
                QStringLiteral("与系统按当前课程权重重算的结果不一致"
                               "（文件值 %1，系统重算 %2）")
                    .arg(fileText, expectedText));
            return false;
        }
        records.push_back(record);
    }

    int localInserted = 0;
    int localUpdated = 0;
    int errorIndex = -1;
    QString importError;
    if (!store->importScores(records, &localInserted, &localUpdated,
                             &errorIndex, &importError)) {
        QString message = importError.isEmpty()
            ? QStringLiteral("导入成绩失败。")
            : importError;
        if (errorIndex >= 0) {
            const int row = layout.headerRow + 1 + errorIndex;
            message = QStringLiteral("第 %1 行：%2").arg(row).arg(message);
        }
        *error = message;
        return false;
    }
    if (inserted) {
        *inserted = localInserted;
    }
    if (updated) {
        *updated = localUpdated;
    }
    return true;
}

QString chooseImportFileWithHint(QWidget *parent, Kind kind)
{
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("dataImportDialog"));
    dialog.setWindowTitle(QStringLiteral("导入%1数据").arg(DataExcel::kindName(kind)));
    dialog.setModal(true);
    dialog.setMinimumWidth(680);

    auto *layout = new QVBoxLayout(&dialog);
    auto *heading = new QLabel(
        QStringLiteral("请选择 .xlsx 文件，系统会自动识别表头并匹配列："), &dialog);
    heading->setStyleSheet(QStringLiteral("font-weight: bold;"));
    layout->addWidget(heading);

    auto *hint = new QLabel(DataExcel::formatHint(kind), &dialog);
    hint->setObjectName(QStringLiteral("importFormatHintLabel"));
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(hint);

    auto *note = new QLabel(
        QStringLiteral("自动识别说明：\n"
                       "· 在前 20 行内查找表头，列顺序不限；\n"
                       "· 识别常见表头别名（如“平时成绩”识别为“平时”，“课程编号”识别为“课程号”）；\n"
                       "· 多余列自动忽略；缺少必需列、同一字段重复出现或数据格式不正确时整批不导入；\n"
                       "· 只读取第一张工作表，不支持 .xls、CSV、加密或损坏文件。"),
        &dialog);
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: #555555;"));
    layout->addWidget(note);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    auto *chooseButton = new QPushButton(QStringLiteral("选择 Excel 文件…"), &dialog);
    chooseButton->setObjectName(QStringLiteral("chooseImportFileButton"));
    chooseButton->setDefault(true);
    auto *cancelButton = new QPushButton(QStringLiteral("取消"), &dialog);
    cancelButton->setObjectName(QStringLiteral("cancelImportFileButton"));
    buttonRow->addWidget(chooseButton);
    buttonRow->addWidget(cancelButton);
    layout->addLayout(buttonRow);

    QString selectedPath;
    QObject::connect(chooseButton, &QPushButton::clicked, &dialog,
                     [&dialog, &selectedPath]() {
        const QString path = QFileDialog::getOpenFileName(
            &dialog,
            QStringLiteral("选择 Excel 数据文件"),
            QString(),
            QStringLiteral("Excel 工作簿 (*.xlsx)"));
        if (path.isEmpty()) {
            dialog.reject();
            return;
        }
        selectedPath = path;
        dialog.accept();
    });
    QObject::connect(cancelButton, &QPushButton::clicked,
                     &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return QString();
    }
    return selectedPath;
}

struct ExportColumn
{
    QString header;
    bool numeric = false;
    double width = 12.0;
};

bool addFrozenHeaderAndAutoFilter(const QString &filePath,
                                  int lastRow,
                                  int lastColumn)
{
    const QString tempPath = filePath + QStringLiteral(".studentScore.tmp");
    const QString backupPath = filePath + QStringLiteral(".studentScore.bak");
    QFile::remove(tempPath);
    QFile::remove(backupPath);

    const QByteArray frozenPane =
        "<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" "
        "state=\"frozen\"/>"
        "<selection pane=\"bottomLeft\" activeCell=\"A2\" sqref=\"A2\"/>";
    const QByteArray autoFilter =
        QByteArray("<autoFilter ref=\"A1:")
        + excelColumnName(lastColumn).toUtf8()
        + QByteArray::number(lastRow) + QByteArray("\"/>");

    bool rewritten = false;
    {
        QXlsx::ZipReader reader(filePath);
        if (!reader.exists()) {
            return false;
        }
        QXlsx::ZipWriter writer(tempPath);
        bool foundWorksheet = false;
        const QStringList paths = reader.filePaths();
        for (const QString &path : paths) {
            QByteArray data = reader.fileData(path);
            if (path == QStringLiteral("xl/worksheets/sheet1.xml")) {
                const int viewStart = data.indexOf("<sheetView ");
                const int tagEnd =
                    viewStart >= 0 ? data.indexOf('>', viewStart) : -1;
                if (tagEnd > viewStart) {
                    if (data.at(tagEnd - 1) == '/') {
                        const QByteArray openTag =
                            data.mid(viewStart, tagEnd - viewStart - 1);
                        data.replace(viewStart, tagEnd - viewStart + 1,
                                     openTag + '>' + frozenPane
                                         + "</sheetView>");
                    } else {
                        const int closePos =
                            data.indexOf("</sheetView>", tagEnd);
                        if (closePos >= 0) {
                            data.replace(closePos, 0, frozenPane);
                        }
                    }
                }
                const QByteArray sheetDataEnd = "</sheetData>";
                const int sheetDataEndPos = data.indexOf(sheetDataEnd);
                if (sheetDataEndPos >= 0 && !data.contains("<autoFilter ")) {
                    data.replace(sheetDataEndPos + sheetDataEnd.size(), 0,
                                 autoFilter);
                }
                foundWorksheet = true;
            }
            writer.addFile(path, data);
        }
        writer.close();
        rewritten = foundWorksheet && !writer.error();
    }

    if (!rewritten) {
        QFile::remove(tempPath);
        return false;
    }
    if (!QFile::rename(filePath, backupPath)) {
        QFile::remove(tempPath);
        return false;
    }
    if (!QFile::rename(tempPath, filePath)) {
        QFile::rename(backupPath, filePath);
        QFile::remove(tempPath);
        return false;
    }
    QFile::remove(backupPath);
    return true;
}

bool writeWorkbook(QWidget *parent,
                   const QString &defaultFileName,
                   const QString &sheetName,
                   const QString &documentTitle,
                   const QVector<ExportColumn> &columns,
                   const QVector<QVariantList> &rows)
{
    QString filePath = QFileDialog::getSaveFileName(
        parent,
        QStringLiteral("导出%1数据").arg(documentTitle),
        defaultFileName,
        QStringLiteral("Excel 工作簿 (*.xlsx)"));
    if (filePath.isEmpty()) {
        return false;
    }
    if (!filePath.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
        filePath += QStringLiteral(".xlsx");
    }

    QXlsx::Document document;
    if (!document.addSheet(sheetName)) {
        QMessageBox::warning(
            parent, QStringLiteral("导出失败"),
            QStringLiteral("无法创建 Excel 工作簿：\n%1")
                .arg(QDir::toNativeSeparators(filePath)));
        return false;
    }
    document.setDocumentProperty(QStringLiteral("title"), documentTitle);
    document.setDocumentProperty(QStringLiteral("creator"),
                                 QStringLiteral("studentScore"));
    QXlsx::Worksheet *sheet = document.currentWorksheet();
    if (!sheet) {
        QMessageBox::warning(
            parent, QStringLiteral("导出失败"),
            QStringLiteral("无法创建 Excel 工作表：\n%1")
                .arg(QDir::toNativeSeparators(filePath)));
        return false;
    }

    QXlsx::Format headerFormat;
    headerFormat.setFontBold(true);
    headerFormat.setFontColor(QColor(QStringLiteral("#1F3A5F")));
    headerFormat.setPatternBackgroundColor(QColor(QStringLiteral("#D9EAF7")));
    headerFormat.setHorizontalAlignment(QXlsx::Format::AlignHCenter);
    headerFormat.setVerticalAlignment(QXlsx::Format::AlignVCenter);
    headerFormat.setBorderStyle(QXlsx::Format::BorderThin);

    QXlsx::Format textFormat;
    textFormat.setVerticalAlignment(QXlsx::Format::AlignVCenter);
    textFormat.setBorderStyle(QXlsx::Format::BorderThin);

    QXlsx::Format numericFormat;
    numericFormat.setNumberFormat(QStringLiteral("0.00"));
    numericFormat.setHorizontalAlignment(QXlsx::Format::AlignHCenter);
    numericFormat.setVerticalAlignment(QXlsx::Format::AlignVCenter);
    numericFormat.setBorderStyle(QXlsx::Format::BorderThin);

    bool ok = true;
    for (int column = 0; column < columns.size(); ++column) {
        ok = sheet->writeString(1, column + 1, columns.at(column).header,
                                headerFormat) && ok;
    }
    document.setRowHeight(1, 24.0);

    for (int rowIndex = 0; rowIndex < rows.size(); ++rowIndex) {
        const QVariantList &values = rows.at(rowIndex);
        for (int column = 0; column < columns.size(); ++column) {
            const QVariant &value = values.value(column);
            if (columns.at(column).numeric) {
                ok = sheet->writeNumeric(rowIndex + 2, column + 1,
                                         value.toDouble(), numericFormat) && ok;
            } else {
                ok = sheet->writeString(rowIndex + 2, column + 1,
                                        value.toString(), textFormat) && ok;
            }
        }
    }
    for (int column = 0; column < columns.size(); ++column) {
        document.setColumnWidth(column + 1, columns.at(column).width);
    }
    if (!ok || !document.saveAs(filePath)) {
        QMessageBox::warning(
            parent, QStringLiteral("导出失败"),
            QStringLiteral("无法写入 Excel 文件：\n%1\n"
                           "请检查保存位置是否可写，或文件是否正被 Excel/WPS 打开。")
                .arg(QDir::toNativeSeparators(filePath)));
        return false;
    }

    // 冻结首行和自动筛选是增强项；补写失败不影响已生成的可用工作簿。
    addFrozenHeaderAndAutoFilter(filePath, rows.size() + 1, columns.size());

    QMessageBox::information(
        parent, QStringLiteral("导出成功"),
        QStringLiteral("已导出 %1 条记录：\n%2")
            .arg(rows.size())
            .arg(QDir::toNativeSeparators(filePath)));
    return true;
}

bool exportStudents(QWidget *parent, DataStore *store)
{
    if (!store) {
        return false;
    }
    if (store->students().empty()) {
        QMessageBox::information(parent, QStringLiteral("导出学生数据"),
                                 QStringLiteral("没有可导出的学生数据。"));
        return false;
    }
    const QVector<ExportColumn> columns{
        { QStringLiteral("学号"), false, 12.0 },
        { QStringLiteral("姓名"), false, 12.0 },
        { QStringLiteral("班级"), false, 14.0 },
        { QStringLiteral("专业"), false, 26.0 },
    };
    QVector<QVariantList> rows;
    for (const Student &student : store->students()) {
        rows.append({ student.id, student.name, student.className, student.major });
    }
    return writeWorkbook(parent, QStringLiteral("学生数据.xlsx"),
                         QStringLiteral("学生信息"), QStringLiteral("学生"),
                         columns, rows);
}

bool exportCourses(QWidget *parent, DataStore *store)
{
    if (!store) {
        return false;
    }
    if (store->courses().empty()) {
        QMessageBox::information(parent, QStringLiteral("导出课程数据"),
                                 QStringLiteral("没有可导出的课程数据。"));
        return false;
    }
    const QVector<ExportColumn> columns{
        { QStringLiteral("课程号"), false, 12.0 },
        { QStringLiteral("课程名"), false, 24.0 },
        { QStringLiteral("学分"), true, 9.0 },
        { QStringLiteral("平时权重"), true, 11.0 },
        { QStringLiteral("实验权重"), true, 11.0 },
        { QStringLiteral("期中权重"), true, 11.0 },
        { QStringLiteral("期末权重"), true, 11.0 },
    };
    QVector<QVariantList> rows;
    for (const Course &course : store->courses()) {
        rows.append({ course.id, course.name, course.credit,
                      course.usualWeight, course.labWeight,
                      course.midtermWeight, course.finalWeight });
    }
    return writeWorkbook(parent, QStringLiteral("课程数据.xlsx"),
                         QStringLiteral("课程信息"), QStringLiteral("课程"),
                         columns, rows);
}

bool exportScores(QWidget *parent,
                  DataStore *store,
                  const UserSession &session)
{
    if (!store) {
        return false;
    }
    const bool ownOnly = Permissions::isOwnDataOnly(session);

    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("exportScoresDialog"));
    dialog.setWindowTitle(QStringLiteral("导出成绩数据"));
    dialog.setModal(true);
    dialog.setMinimumWidth(380);

    auto *layout = new QVBoxLayout(&dialog);
    auto *intro = new QLabel(
        QStringLiteral("选择要导出哪个学生、哪门课程的成绩；可以选择全部。"), &dialog);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto *studentCombo = new QComboBox(&dialog);
    studentCombo->setObjectName(QStringLiteral("exportStudentFilterCombo"));
    if (ownOnly) {
        const Student *student = store->findStudent(session.userId);
        if (!student) {
            QMessageBox::warning(
                parent, QStringLiteral("无法导出成绩数据"),
                QStringLiteral("当前学生账号没有对应的学生信息，无法导出。"));
            return false;
        }
        studentCombo->addItem(
            QStringLiteral("%1 %2（本人）").arg(student->id, student->name),
            student->id);
        studentCombo->setEnabled(false);
    } else {
        studentCombo->addItem(QStringLiteral("全部学生"), QString());
        for (const Student &student : store->students()) {
            studentCombo->addItem(
                QStringLiteral("%1 %2").arg(student.id, student.name),
                student.id);
        }
    }

    auto *courseCombo = new QComboBox(&dialog);
    courseCombo->setObjectName(QStringLiteral("exportCourseFilterCombo"));
    courseCombo->addItem(QStringLiteral("全部课程"), QString());
    for (const Course &course : store->courses()) {
        courseCombo->addItem(
            QStringLiteral("%1 %2").arg(course.id, course.name), course.id);
    }

    auto *form = new QFormLayout;
    form->addRow(QStringLiteral("学生："), studentCombo);
    form->addRow(QStringLiteral("课程："), courseCombo);
    layout->addLayout(form);

    auto *buttonRow = new QHBoxLayout;
    buttonRow->addStretch(1);
    auto *cancelButton = new QPushButton(QStringLiteral("取消"), &dialog);
    cancelButton->setObjectName(QStringLiteral("exportCancelButton"));
    auto *confirmButton = new QPushButton(QStringLiteral("导出…"), &dialog);
    confirmButton->setObjectName(QStringLiteral("exportConfirmButton"));
    confirmButton->setDefault(true);
    buttonRow->addWidget(cancelButton);
    buttonRow->addWidget(confirmButton);
    layout->addLayout(buttonRow);
    QObject::connect(cancelButton, &QPushButton::clicked,
                     &dialog, &QDialog::reject);
    QObject::connect(confirmButton, &QPushButton::clicked,
                     &dialog, &QDialog::accept);

    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }

    QString selectedStudentId = studentCombo->currentData().toString();
    const QString selectedCourseId = courseCombo->currentData().toString();
    if (ownOnly) {
        selectedStudentId = session.userId;
    }

    const QVector<ExportColumn> columns{
        { QStringLiteral("学号"), false, 12.0 },
        { QStringLiteral("姓名"), false, 12.0 },
        { QStringLiteral("课程号"), false, 12.0 },
        { QStringLiteral("课程名"), false, 24.0 },
        { QStringLiteral("平时"), true, 9.0 },
        { QStringLiteral("实验"), true, 9.0 },
        { QStringLiteral("期中"), true, 9.0 },
        { QStringLiteral("期末"), true, 9.0 },
        { QStringLiteral("总评"), true, 10.0 },
    };
    QVector<QVariantList> rows;
    for (const ScoreRecord &score : store->scores()) {
        if (!selectedStudentId.isEmpty() && score.studentId != selectedStudentId) {
            continue;
        }
        if (!selectedCourseId.isEmpty() && score.courseId != selectedCourseId) {
            continue;
        }
        const Student *student = store->findStudent(score.studentId);
        const Course *course = store->findCourse(score.courseId);
        rows.append({
            score.studentId,
            student ? student->name : QString(),
            score.courseId,
            course ? course->name : QString(),
            score.usual,
            score.lab,
            score.midterm,
            score.finalExam,
            store->totalScore(score),
        });
    }
    if (rows.isEmpty()) {
        QMessageBox::information(
            parent, QStringLiteral("导出成绩数据"),
            QStringLiteral("当前筛选条件下没有可导出的成绩记录。"));
        return false;
    }
    return writeWorkbook(parent, QStringLiteral("成绩数据.xlsx"),
                         QStringLiteral("成绩明细"), QStringLiteral("成绩"),
                         columns, rows);
}

} // namespace

namespace DataExcel {

QString kindName(Kind kind)
{
    switch (kind) {
    case Kind::Students:
        return QStringLiteral("学生");
    case Kind::Courses:
        return QStringLiteral("课程");
    case Kind::Scores:
        return QStringLiteral("成绩");
    }
    return QString();
}

QString formatHint(Kind kind)
{
    switch (kind) {
    case Kind::Students:
        return QStringLiteral(
            "必需列：学号、姓名、班级、专业\n"
            "数据：每行 1 名学生，所有必需列均必填\n"
            "示例：20260001 | 张三 | 计科2401 | 计算机科学与技术");
    case Kind::Courses:
        return QStringLiteral(
            "必需列：课程号、课程名、学分、平时权重、实验权重、期中权重、期末权重\n"
            "数据：每行 1 门课程，所有必需列均必填；学分 > 0，权重 0–100 且合计 100\n"
            "示例：C001 | C++程序设计 | 4 | 20 | 20 | 20 | 40");
    case Kind::Scores:
        return QStringLiteral(
            "必需列：学号、姓名、课程号、课程名、平时、实验、期中、期末、总评\n"
            "数据：每行 1 条成绩，所有必需列均必填；四项成绩 0–100\n"
            "总评：必须等于系统按当前课程权重重算的两位小数值\n"
            "示例：20260001 | 张三 | C001 | C++程序设计 | 80 | 85 | 70 | 90 | 83.00");
    }
    return QString();
}

bool canImport(const UserSession &session, Kind kind)
{
    switch (kind) {
    case Kind::Students:
        return Permissions::canEditStudents(session);
    case Kind::Courses:
        return Permissions::canEditCourses(session);
    case Kind::Scores:
        return Permissions::canEditScores(session);
    }
    return false;
}

bool canExport(const UserSession &session, Kind kind)
{
    if (kind == Kind::Scores) {
        // 学生只能导出本人成绩，筛选窗口中会锁定为本人。
        return true;
    }
    return Permissions::canViewAllData(session);
}

bool importInteractive(QWidget *parent,
                       DataStore *store,
                       const UserSession &session,
                       Kind kind)
{
    if (!store || !canImport(session, kind)) {
        QMessageBox::warning(
            parent, QStringLiteral("无法导入数据"),
            QStringLiteral("当前身份没有导入%1数据的权限。").arg(kindName(kind)));
        return false;
    }

    const QString filePath = chooseImportFileWithHint(parent, kind);
    if (filePath.isEmpty()) {
        return false;
    }
    if (!filePath.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
        QMessageBox::warning(
            parent, QStringLiteral("导入%1数据").arg(kindName(kind)),
            QStringLiteral("仅支持 .xlsx 格式的 Excel 工作簿，请重新选择文件。"));
        return false;
    }

    int inserted = 0;
    int updated = 0;
    QString error;
    bool ok = false;
    if (kind == Kind::Students) {
        ok = importStudentsFile(store, filePath, &inserted, &updated, &error);
    } else if (kind == Kind::Courses) {
        ok = importCoursesFile(store, filePath, &inserted, &updated, &error);
    } else {
        ok = importScoresFile(store, filePath, &inserted, &updated, &error);
    }
    if (!ok) {
        QMessageBox::warning(
            parent, QStringLiteral("导入%1数据失败").arg(kindName(kind)),
            error.isEmpty() ? QStringLiteral("导入失败，数据未修改。") : error);
        return false;
    }

    QMessageBox::information(
        parent, QStringLiteral("导入成功"),
        QStringLiteral("已自动识别表头并导入%1数据：\n新增 %2 条、更新 %3 条")
            .arg(kindName(kind))
            .arg(inserted)
            .arg(updated));
    return true;
}

bool exportInteractive(QWidget *parent,
                       DataStore *store,
                       const UserSession &session,
                       Kind kind)
{
    if (!store || !canExport(session, kind)) {
        QMessageBox::warning(
            parent, QStringLiteral("无法导出数据"),
            QStringLiteral("当前身份没有导出%1数据的权限。").arg(kindName(kind)));
        return false;
    }
    if (kind == Kind::Students) {
        return exportStudents(parent, store);
    }
    if (kind == Kind::Courses) {
        return exportCourses(parent, store);
    }
    return exportScores(parent, store, session);
}

} // namespace DataExcel
