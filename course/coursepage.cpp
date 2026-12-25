#include "coursepage.h"

#include "course.h"
#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <xlsxcellrange.h>
#include <xlsxdocument.h>
#include <xlsxworksheet.h>

#include <QAbstractItemView>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPushButton>
#include <QShowEvent>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>

#include <cmath>
#include <functional>
#include <utility>

namespace {

enum Column {
    CheckColumn = 0,
    IdColumn,
    NameColumn,
    CreditColumn,
    UsualColumn,
    LabColumn,
    MidtermColumn,
    FinalColumn,
    ColumnCount,
};

constexpr double kWeightTolerance = 0.01;

const QString kExpectedImportHeader = QStringLiteral(
    "课程号 | 课程名 | 学分 | 平时权重 | 实验权重 | 期中权重 | 期末权重");

const QString kImportFormatHint = QStringLiteral(
    "第1行表头：课程号 | 课程名 | 学分 | 平时权重 | 实验权重 | 期中权重 | 期末权重\n"
    "第2行起：每行1门课程，7列均必填；学分大于0，权重0–100且合计100\n"
    "示例：C001 | C++程序设计 | 4 | 20 | 20 | 20 | 40\n"
    "提示：表格的“选择”复选框列不是导入列；权重写数值，不带 %。");

bool setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

QString formatNumber(double value)
{
    QString text = QString::number(value, 'f', 2);
    while (text.endsWith(QLatin1Char('0'))) {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return text;
}

QString withExpectedImportHeader(const QString &message)
{
    return message + QStringLiteral("\n期望表头：") + kExpectedImportHeader;
}

bool isNumericVariant(const QVariant &value)
{
    switch (value.typeId()) {
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::Long:
    case QMetaType::ULong:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Short:
    case QMetaType::UShort:
        return true;
    default:
        return false;
    }
}

QString numberToText(double value)
{
    if (std::isfinite(value) && std::floor(value) == value
        && std::fabs(value) < 1e15) {
        return QString::number(value, 'f', 0);
    }
    return QString::number(value, 'g', 15);
}

QString courseCellText(const QVariant &value)
{
    if (value.isNull()) {
        return QString();
    }
    if (value.typeId() == QMetaType::QString) {
        return value.toString().trimmed();
    }
    if (isNumericVariant(value)) {
        return numberToText(value.toDouble()).trimmed();
    }
    return QString();
}

bool courseCellBlank(const QVariant &value)
{
    if (value.isNull()) {
        return true;
    }
    if (value.typeId() == QMetaType::QString) {
        return value.toString().trimmed().isEmpty();
    }
    return false;
}

bool parseNumericCell(const QVariant &value, double *number)
{
    if (!number || value.isNull()) {
        return false;
    }
    if (value.typeId() == QMetaType::QString) {
        const QString text = value.toString().trimmed();
        if (text.isEmpty() || text.contains(QLatin1Char('%'))) {
            return false;
        }
        bool ok = false;
        const double parsed = text.toDouble(&ok);
        if (!ok || !std::isfinite(parsed)) {
            return false;
        }
        *number = parsed;
        return true;
    }
    if (isNumericVariant(value)) {
        const double parsed = value.toDouble();
        if (!std::isfinite(parsed)) {
            return false;
        }
        *number = parsed;
        return true;
    }
    return false;
}

// 解析第一张工作表；只做读取和格式校验，不修改 DataStore。
bool parseCourseWorkbook(const QString &filePath,
                         std::vector<Course> *records,
                         QString *error)
{
    if (records) {
        records->clear();
    }
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (QFileInfo(filePath).suffix().compare(
            QStringLiteral("xlsx"), Qt::CaseInsensitive) != 0) {
        return fail(QStringLiteral(
            "只支持 .xlsx 格式的 Excel 文件（不支持 .xls、CSV 等）"));
    }

    QXlsx::Document document(filePath);
    if (!document.load()) {
        return fail(QStringLiteral(
            "无法读取 Excel 文件，请确认文件存在且是有效的 .xlsx 工作簿"));
    }

    if (document.sheetNames().isEmpty()) {
        return fail(withExpectedImportHeader(
            QStringLiteral("第 1 行表头错误：工作簿中没有工作表")));
    }
    if (!document.selectSheet(0)) {
        return fail(withExpectedImportHeader(
            QStringLiteral("第 1 行表头错误：无法读取第一张工作表")));
    }
    QXlsx::Worksheet *sheet = document.currentWorksheet();
    if (!sheet) {
        return fail(withExpectedImportHeader(
            QStringLiteral("第 1 行表头错误：无法读取第一张工作表")));
    }

    const QXlsx::CellRange range = sheet->dimension();
    if (!range.isValid() || range.lastRow() < 1 || range.lastColumn() < 1) {
        return fail(withExpectedImportHeader(
            QStringLiteral("第 1 行表头错误：第一张工作表为空")));
    }

    const int lastRow = range.lastRow();
    const int lastColumn = range.lastColumn();
    const QStringList expectedColumns{
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("学分"),
        QStringLiteral("平时权重"),
        QStringLiteral("实验权重"),
        QStringLiteral("期中权重"),
        QStringLiteral("期末权重"),
    };
    const int requiredColumns = expectedColumns.size();

    // 第 1 行表头：仅忽略首尾空白，其余必须逐列完全一致。
    for (int column = requiredColumns + 1; column <= lastColumn; ++column) {
        const QString extra = courseCellText(sheet->read(1, column));
        if (!extra.isEmpty()) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 1 行表头错误：多出第 %1 列“%2”，只允许 %3 列")
                    .arg(column)
                    .arg(extra)
                    .arg(requiredColumns)));
        }
    }
    if (lastColumn < requiredColumns) {
        return fail(withExpectedImportHeader(
            QStringLiteral("第 1 行表头错误：缺少列，应有 %1 列，实际为 %2 列")
                .arg(requiredColumns)
                .arg(lastColumn)));
    }
    for (int column = 1; column <= requiredColumns; ++column) {
        const QString actual = courseCellText(sheet->read(1, column));
        const QString expected = expectedColumns.at(column - 1);
        if (actual != expected) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 1 行表头错误：第 %1 列应为“%2”，实际为“%3”")
                    .arg(column)
                    .arg(expected,
                         actual.isEmpty() ? QStringLiteral("（空）") : actual)));
        }
    }

    if (lastRow < 2) {
        return fail(withExpectedImportHeader(
            QStringLiteral("没有数据行：第 2 行起至少应有 1 行课程数据")));
    }

    const QStringList numericNames{
        QStringLiteral("学分"),
        QStringLiteral("平时权重"),
        QStringLiteral("实验权重"),
        QStringLiteral("期中权重"),
        QStringLiteral("期末权重"),
    };
    std::vector<Course> parsed;
    parsed.reserve(static_cast<std::size_t>(lastRow - 1));

    for (int row = 2; row <= lastRow; ++row) {
        bool rowBlank = true;
        for (int column = 1; column <= lastColumn; ++column) {
            if (!courseCellBlank(sheet->read(row, column))) {
                rowBlank = false;
                break;
            }
        }
        if (rowBlank) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 %1 行为空行，数据区不允许空行").arg(row)));
        }

        for (int column = requiredColumns + 1; column <= lastColumn; ++column) {
            if (!courseCellBlank(sheet->read(row, column))) {
                return fail(withExpectedImportHeader(
                    QStringLiteral("第 %1 行：第 %2 列存在多余内容，只允许 %3 列")
                        .arg(row)
                        .arg(column)
                        .arg(requiredColumns)));
            }
        }

        const QString id = courseCellText(sheet->read(row, 1));
        const QString name = courseCellText(sheet->read(row, 2));
        if (id.isEmpty()) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 %1 行，“课程号”：不能为空").arg(row)));
        }
        if (name.isEmpty()) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 %1 行，“课程名”：不能为空").arg(row)));
        }

        double numbers[5] = {0.0, 0.0, 0.0, 0.0, 0.0};
        for (int i = 0; i < 5; ++i) {
            const QVariant value = sheet->read(row, 3 + i);
            if (courseCellBlank(value)) {
                return fail(withExpectedImportHeader(
                    QStringLiteral("第 %1 行，“%2”：不能为空")
                        .arg(row)
                        .arg(numericNames.at(i))));
            }
            if (!parseNumericCell(value, &numbers[i])) {
                return fail(withExpectedImportHeader(
                    QStringLiteral("第 %1 行，“%2”：必须是有效数字（不能带百分号、单位或文字）")
                        .arg(row)
                        .arg(numericNames.at(i))));
            }
        }

        Course course;
        course.id = id;
        course.name = name;
        course.credit = numbers[0];
        course.usualWeight = numbers[1];
        course.labWeight = numbers[2];
        course.midtermWeight = numbers[3];
        course.finalWeight = numbers[4];

        if (course.credit <= 0.0) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 %1 行，“学分”：必须大于 0").arg(row)));
        }
        const double weights[4] = {
            course.usualWeight,
            course.labWeight,
            course.midtermWeight,
            course.finalWeight,
        };
        for (int i = 0; i < 4; ++i) {
            if (weights[i] < 0.0 || weights[i] > 100.0) {
                return fail(withExpectedImportHeader(
                    QStringLiteral("第 %1 行，“%2”：权重必须在 0–100 之间")
                        .arg(row)
                        .arg(numericNames.at(i + 1))));
            }
        }
        const double totalWeight = course.usualWeight + course.labWeight
            + course.midtermWeight + course.finalWeight;
        if (std::fabs(totalWeight - 100.0) > kWeightTolerance) {
            return fail(withExpectedImportHeader(
                QStringLiteral("第 %1 行，“平时权重、实验权重、期中权重、期末权重”：四项权重之和必须为 100（当前为 %2）")
                    .arg(row)
                    .arg(formatNumber(totalWeight))));
        }

        parsed.push_back(course);
    }

    if (parsed.empty()) {
        return fail(withExpectedImportHeader(
            QStringLiteral("没有数据行：第 2 行起至少应有 1 行课程数据")));
    }
    if (records) {
        *records = std::move(parsed);
    }
    return true;
}

QTableWidgetItem *makeItem(const QString &text, bool numeric)
{
    auto *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    if (numeric) {
        item->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    return item;
}

QTableWidgetItem *makeCheckItem()
{
    auto *item = new QTableWidgetItem;
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable
                   | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Unchecked);
    item->setTextAlignment(Qt::AlignCenter);
    item->setToolTip(QStringLiteral("勾选可多选；支持 Ctrl/Shift 选择多行"));
    return item;
}

QDoubleSpinBox *createSpinBox(QWidget *parent,
                              const QString &objectName,
                              double minimum,
                              double maximum,
                              double step,
                              const QString &suffix)
{
    auto *spin = new QDoubleSpinBox(parent);
    spin->setObjectName(objectName);
    spin->setDecimals(2);
    spin->setRange(minimum, maximum);
    spin->setSingleStep(step);
    spin->setSuffix(suffix);
    return spin;
}

// 统一使用中文按钮，避免依赖 Qt 翻译文件。
void showInformation(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Information, title, text,
                    QMessageBox::NoButton, parent);
    QPushButton *okButton = box.addButton(QStringLiteral("确定"),
                                          QMessageBox::AcceptRole);
    box.setDefaultButton(okButton);
    box.exec();
}

void showWarning(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Warning, title, text,
                    QMessageBox::NoButton, parent);
    QPushButton *okButton = box.addButton(QStringLiteral("确定"),
                                          QMessageBox::AcceptRole);
    box.setDefaultButton(okButton);
    box.exec();
}

bool confirmAction(QWidget *parent,
                   const QString &title,
                   const QString &text,
                   const QString &actionText)
{
    QMessageBox box(QMessageBox::Question, title, text,
                    QMessageBox::NoButton, parent);
    QPushButton *actionButton = box.addButton(actionText,
                                              QMessageBox::DestructiveRole);
    QPushButton *cancelButton = box.addButton(QStringLiteral("取消"),
                                              QMessageBox::RejectRole);
    box.setDefaultButton(cancelButton);
    box.exec();
    return box.clickedButton() == actionButton;
}

// 新增 / 编辑课程共用弹窗。
class CourseDialog : public QDialog
{
public:
    enum class Mode { Add, Edit };
    using Submit = std::function<bool(const Course &, QString *)>;

    CourseDialog(Mode mode, const Course &initial, Submit submit,
                 QWidget *parent = nullptr)
        : QDialog(parent)
        , m_mode(mode)
        , m_submit(std::move(submit))
    {
        setObjectName(QStringLiteral("courseDialog"));
        setWindowTitle(m_mode == Mode::Add ? QStringLiteral("新增课程")
                                           : QStringLiteral("编辑课程"));
        setModal(true);
        setMinimumWidth(400);

        m_idEdit = new QLineEdit(initial.id, this);
        m_idEdit->setObjectName(QStringLiteral("courseIdEdit"));
        m_idEdit->setPlaceholderText(QStringLiteral("例如 C001"));
        m_idEdit->setReadOnly(m_mode == Mode::Edit);
        if (m_mode == Mode::Edit) {
            m_idEdit->setToolTip(QStringLiteral("课程号创建后不可修改"));
        }

        m_nameEdit = new QLineEdit(initial.name, this);
        m_nameEdit->setObjectName(QStringLiteral("courseNameEdit"));
        m_nameEdit->setPlaceholderText(QStringLiteral("请输入课程名"));

        m_creditSpin = createSpinBox(this, QStringLiteral("creditSpin"),
                                     0.0, 1000.0, 0.5, QString());
        m_usualSpin = createSpinBox(this, QStringLiteral("usualWeightSpin"),
                                    0.0, 100.0, 1.0, QStringLiteral(" %"));
        m_labSpin = createSpinBox(this, QStringLiteral("labWeightSpin"),
                                  0.0, 100.0, 1.0, QStringLiteral(" %"));
        m_midtermSpin = createSpinBox(this, QStringLiteral("midtermWeightSpin"),
                                      0.0, 100.0, 1.0, QStringLiteral(" %"));
        m_finalSpin = createSpinBox(this, QStringLiteral("finalWeightSpin"),
                                    0.0, 100.0, 1.0, QStringLiteral(" %"));

        m_creditSpin->setValue(initial.credit);
        m_usualSpin->setValue(initial.usualWeight);
        m_labSpin->setValue(initial.labWeight);
        m_midtermSpin->setValue(initial.midtermWeight);
        m_finalSpin->setValue(initial.finalWeight);

        auto *form = new QFormLayout;
        form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        form->addRow(QStringLiteral("课程号："), m_idEdit);
        form->addRow(QStringLiteral("课程名："), m_nameEdit);
        form->addRow(QStringLiteral("学分："), m_creditSpin);
        form->addRow(QStringLiteral("平时权重："), m_usualSpin);
        form->addRow(QStringLiteral("实验权重："), m_labSpin);
        form->addRow(QStringLiteral("期中权重："), m_midtermSpin);
        form->addRow(QStringLiteral("期末权重："), m_finalSpin);

        auto *hint = new QLabel(
            QStringLiteral("四项权重均在 0–100 之间，合计必须为 100。"), this);
        hint->setWordWrap(true);
        hint->setStyleSheet(QStringLiteral("color: gray;"));

        auto *buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        QPushButton *okButton = buttons->button(QDialogButtonBox::Ok);
        okButton->setText(QStringLiteral("确定"));
        okButton->setObjectName(QStringLiteral("courseDialogOkButton"));
        okButton->setDefault(true);
        QPushButton *cancelButton = buttons->button(QDialogButtonBox::Cancel);
        cancelButton->setText(QStringLiteral("取消"));
        cancelButton->setObjectName(QStringLiteral("courseDialogCancelButton"));

        connect(buttons, &QDialogButtonBox::accepted,
                this, &CourseDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected,
                this, &QDialog::reject);

        auto *layout = new QVBoxLayout(this);
        layout->addLayout(form);
        layout->addWidget(hint);
        layout->addWidget(buttons);

        if (m_mode == Mode::Add) {
            m_idEdit->setFocus();
        } else {
            m_nameEdit->setFocus();
            m_nameEdit->selectAll();
        }
    }

    Course course() const
    {
        Course result;
        result.id = m_idEdit->text().trimmed();
        result.name = m_nameEdit->text().trimmed();
        result.credit = m_creditSpin->value();
        result.usualWeight = m_usualSpin->value();
        result.labWeight = m_labSpin->value();
        result.midtermWeight = m_midtermSpin->value();
        result.finalWeight = m_finalSpin->value();
        return result;
    }

protected:
    void accept() override
    {
        const Course candidate = course();
        QString error;
        if (!validate(candidate, &error)) {
            showWarning(this, QStringLiteral("输入有误"), error);
            return;
        }
        if (m_submit && !m_submit(candidate, &error)) {
            showWarning(this,
                        m_mode == Mode::Add
                            ? QStringLiteral("新增课程失败")
                            : QStringLiteral("编辑课程失败"),
                        error);
            return;
        }
        QDialog::accept();
    }

private:
    bool validate(const Course &candidate, QString *error) const
    {
        if (candidate.id.isEmpty()) {
            return setError(error, QStringLiteral("课程号不能为空"));
        }
        if (candidate.name.isEmpty()) {
            return setError(error, QStringLiteral("课程名不能为空"));
        }
        if (!std::isfinite(candidate.credit) || candidate.credit <= 0.0) {
            return setError(error, QStringLiteral("学分必须大于 0"));
        }

        const double weights[] = {
            candidate.usualWeight,
            candidate.labWeight,
            candidate.midtermWeight,
            candidate.finalWeight,
        };
        for (double weight : weights) {
            if (!std::isfinite(weight) || weight < 0.0 || weight > 100.0) {
                return setError(
                    error, QStringLiteral("每项权重必须在 0–100 之间"));
            }
        }

        const double totalWeight = candidate.usualWeight + candidate.labWeight
            + candidate.midtermWeight + candidate.finalWeight;
        if (std::fabs(totalWeight - 100.0) > kWeightTolerance) {
            return setError(
                error,
                QStringLiteral("四项权重之和必须为 100（当前为 %1）")
                    .arg(formatNumber(totalWeight)));
        }
        return true;
    }

    Mode m_mode = Mode::Add;
    Submit m_submit;
    QLineEdit *m_idEdit = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QDoubleSpinBox *m_creditSpin = nullptr;
    QDoubleSpinBox *m_usualSpin = nullptr;
    QDoubleSpinBox *m_labSpin = nullptr;
    QDoubleSpinBox *m_midtermSpin = nullptr;
    QDoubleSpinBox *m_finalSpin = nullptr;
};

int measuredColumnWidth(const QTableWidget *table, int column)
{
    const QHeaderView *header = table->horizontalHeader();
    int width = header->sectionSizeHint(column);
    const QFontMetrics headerMetrics(header->font());
    if (const QTableWidgetItem *headerItem =
            table->horizontalHeaderItem(column)) {
        width = qMax(width,
                     headerMetrics.horizontalAdvance(headerItem->text()) + 24);
    }
    for (int row = 0; row < table->rowCount(); ++row) {
        if (table->isRowHidden(row)) {
            continue;
        }
        const QTableWidgetItem *item = table->item(row, column);
        if (!item) {
            continue;
        }
        width = qMax(width,
                     QFontMetrics(item->font()).horizontalAdvance(item->text())
                         + 24);
    }
    return width;
}

} // namespace

CoursePage::CoursePage(DataStore *store,
                       const UserSession &session,
                       QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_session(&session)
{
    setObjectName(QStringLiteral("coursePage"));

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(10);

    auto *searchLayout = new QHBoxLayout;
    auto *searchLabel = new QLabel(QStringLiteral("搜索："), this);
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("courseSearchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("输入课程号或课程名"));
    m_searchEdit->setClearButtonEnabled(true);
    m_clearSearchButton = new QPushButton(QStringLiteral("清除搜索"), this);
    m_clearSearchButton->setObjectName(QStringLiteral("clearSearchButton"));
    searchLayout->addWidget(searchLabel);
    searchLayout->addWidget(m_searchEdit, 1);
    searchLayout->addWidget(m_clearSearchButton);
    rootLayout->addLayout(searchLayout);

    auto *actionLayout = new QHBoxLayout;
    m_addButton = new QPushButton(QStringLiteral("新增"), this);
    m_addButton->setObjectName(QStringLiteral("addCourseButton"));
    m_importButton = new QPushButton(QStringLiteral("导入"), this);
    m_importButton->setObjectName(QStringLiteral("importCoursesButton"));
    m_importButton->setToolTip(
        QStringLiteral("从 .xlsx 文件批量导入课程：已有课程号更新，新课程号新增"));
    // v2.4 后续：导入统一移到主窗口“数据 → 导入数据”菜单，本页不再显示导入按钮。
    m_importButton->hide();
    m_editButton = new QPushButton(QStringLiteral("编辑"), this);
    m_editButton->setObjectName(QStringLiteral("editCourseButton"));
    m_multiSelectButton = new QPushButton(QStringLiteral("多选"), this);
    m_multiSelectButton->setObjectName(QStringLiteral("multiSelectButton"));
    m_multiSelectButton->setCheckable(true);
    m_multiSelectButton->setToolTip(
        QStringLiteral("开启后显示复选框，可勾选多门课程；支持 Shift/Ctrl 选择多行"));
    m_deleteButton = new QPushButton(QStringLiteral("删除"), this);
    m_deleteButton->setObjectName(QStringLiteral("deleteCourseButton"));
    m_deleteButton->setToolTip(
        QStringLiteral("可一次删除多门课程；在表格中勾选或按 Ctrl/Shift 选择多行"));
    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName(QStringLiteral("courseCountLabel"));
    actionLayout->addWidget(m_addButton);
    actionLayout->addWidget(m_editButton);
    actionLayout->addWidget(m_multiSelectButton);
    actionLayout->addWidget(m_deleteButton);
    actionLayout->addStretch(1);
    actionLayout->addWidget(m_countLabel);
    rootLayout->addLayout(actionLayout);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("courseTable"));
    m_table->setColumnCount(ColumnCount);
    m_table->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("选择"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("学分"),
        QStringLiteral("平时权重"),
        QStringLiteral("实验权重"),
        QStringLiteral("期中权重"),
        QStringLiteral("期末权重"),
    });
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);

    QHeaderView *header = m_table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(true);
    m_table->setColumnWidth(CheckColumn, 56);
    connect(header, &QHeaderView::sectionResized, this,
            [this](int logicalIndex, int, int) {
                if (!m_adjustingColumns
                    && (QApplication::mouseButtons() & Qt::LeftButton)
                    && logicalIndex != ColumnCount - 1) {
                    m_userAdjustedColumns = true;
                }
            });
    rootLayout->addWidget(m_table, 1);

    connect(m_searchEdit, &QLineEdit::textChanged,
            this, &CoursePage::refresh);
    connect(m_clearSearchButton, &QPushButton::clicked,
            this, &CoursePage::clearSearch);
    connect(m_addButton, &QPushButton::clicked,
            this, &CoursePage::addCourse);
    connect(m_editButton, &QPushButton::clicked,
            this, &CoursePage::editSelectedCourse);
    connect(m_multiSelectButton, &QPushButton::toggled,
            this, &CoursePage::setMultiSelectMode);
    connect(m_deleteButton, &QPushButton::clicked,
            this, &CoursePage::deleteSelectedCourses);
    connect(m_importButton, &QPushButton::clicked,
            this, &CoursePage::importCoursesFromExcel);
    connect(m_table, &QTableWidget::cellDoubleClicked,
            this, [this](int row, int column) {
                if (column == CheckColumn) {
                    return;
                }
                m_table->clearSelection();
                m_table->selectRow(row);
                editSelectedCourse();
            });
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &CoursePage::updateCheckStatesFromSelection);
    connect(m_table, &QTableWidget::itemChanged,
            this, &CoursePage::onItemChanged);
    m_table->viewport()->installEventFilter(this);
    setMultiSelectMode(false);

    if (!Permissions::canEditCourses(session)) {
        m_addButton->hide();
        m_editButton->hide();
        m_multiSelectButton->hide();
        m_deleteButton->hide();
        m_importButton->setEnabled(false);
        m_importButton->hide();
        m_table->setColumnHidden(CheckColumn, true);
    }

    if (m_store) {
        connect(m_store, &DataStore::changed, this, &CoursePage::refresh);
    }
    refresh();
}

bool CoursePage::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_table || watched != m_table->viewport()) {
        return QWidget::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
        break;
    default:
        return QWidget::eventFilter(watched, event);
    }

    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton) {
        return QWidget::eventFilter(watched, event);
    }

    const QModelIndex index = m_table->indexAt(
        mouseEvent->position().toPoint());

    if (event->type() == QEvent::MouseButtonPress) {
        m_toggleSelectionRow = -1;
        if (!index.isValid()) {
            return QWidget::eventFilter(watched, event);
        }
        if (index.column() == CheckColumn) {
            handleCheckColumnClick(index.row(), mouseEvent->modifiers());
            return true;
        }
        if (mouseEvent->modifiers() == Qt::NoModifier
            && m_table->selectionModel()) {
            const QModelIndexList selected =
                m_table->selectionModel()->selectedRows();
            if (selected.size() == 1 && selected.first().row() == index.row()) {
                m_toggleSelectionRow = index.row();
            }
        }
        if (!(mouseEvent->modifiers() & Qt::ShiftModifier)) {
            m_anchorRow = index.row();
        }
        return QWidget::eventFilter(watched, event);
    }

    if (event->type() == QEvent::MouseButtonDblClick) {
        m_toggleSelectionRow = -1;
    }

    // 复选框列的释放/双击由本页处理，避免委托再翻转一次勾选状态。
    if (index.isValid() && index.column() == CheckColumn) {
        return true;
    }

    if (event->type() == QEvent::MouseButtonRelease) {
        const bool clearAgain = m_toggleSelectionRow >= 0
            && mouseEvent->modifiers() == Qt::NoModifier
            && index.isValid() && index.row() == m_toggleSelectionRow;
        m_toggleSelectionRow = -1;
        if (clearAgain) {
            m_table->clearSelection();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void CoursePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        if (!m_userAdjustedColumns) {
            fitColumnsToContents();
        }
    });
}

void CoursePage::fitColumnsToContents()
{
    if (!m_table) {
        return;
    }
    m_adjustingColumns = true;
    for (int column = IdColumn; column < FinalColumn; ++column) {
        m_table->resizeColumnToContents(column);
        m_table->setColumnWidth(
            column, qMax(m_table->columnWidth(column),
                         measuredColumnWidth(m_table, column)));
    }
    m_adjustingColumns = false;
}

void CoursePage::refresh()
{
    if (!m_table) {
        return;
    }

    const QStringList selectedIds = selectedCourseIds();
    m_populating = true;
    m_table->setRowCount(0);
    m_anchorRow = -1;

    if (m_store) {
        const QString keyword = m_searchEdit
            ? m_searchEdit->text().trimmed()
            : QString();
        for (const Course &course : m_store->courses()) {
            if (!keyword.isEmpty()
                && !course.id.contains(keyword, Qt::CaseInsensitive)
                && !course.name.contains(keyword, Qt::CaseInsensitive)) {
                continue;
            }

            const int row = m_table->rowCount();
            m_table->insertRow(row);
            m_table->setItem(row, CheckColumn, makeCheckItem());
            m_table->setItem(row, IdColumn, makeItem(course.id, false));
            m_table->setItem(row, NameColumn, makeItem(course.name, false));
            m_table->setItem(row, CreditColumn,
                             makeItem(formatNumber(course.credit), true));
            m_table->setItem(row, UsualColumn,
                             makeItem(formatNumber(course.usualWeight), true));
            m_table->setItem(row, LabColumn,
                             makeItem(formatNumber(course.labWeight), true));
            m_table->setItem(row, MidtermColumn,
                             makeItem(formatNumber(course.midtermWeight), true));
            m_table->setItem(row, FinalColumn,
                             makeItem(formatNumber(course.finalWeight), true));
        }
    }
    m_populating = false;

    restoreSelectionByIds(selectedIds);
    // 默认按内容适配列宽，避免默认尺寸遮挡表头或单元格；用户拖动过列宽后保持手动宽度。
    if (!m_userAdjustedColumns) {
        fitColumnsToContents();
    }
    updateCountLabel();
}

QStringList CoursePage::selectedCourseIds() const
{
    QStringList ids;
    if (!m_table || !m_table->selectionModel()) {
        return ids;
    }
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (!m_table->selectionModel()->isRowSelected(row, QModelIndex())) {
            continue;
        }
        const QTableWidgetItem *item = m_table->item(row, IdColumn);
        if (item && !item->text().isEmpty()) {
            ids.append(item->text());
        }
    }
    return ids;
}

QSet<int> CoursePage::selectedRowNumbers() const
{
    QSet<int> rows;
    if (!m_table || !m_table->selectionModel()) {
        return rows;
    }
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (m_table->selectionModel()->isRowSelected(row, QModelIndex())) {
            rows.insert(row);
        }
    }
    return rows;
}

void CoursePage::applySelectedRows(const QSet<int> &rows)
{
    if (!m_table || !m_table->selectionModel()) {
        return;
    }
    QItemSelectionModel *selection = m_table->selectionModel();
    selection->clearSelection();
    for (int row : rows) {
        if (row < 0 || row >= m_table->rowCount()) {
            continue;
        }
        selection->select(m_table->model()->index(row, IdColumn),
                          QItemSelectionModel::Select
                              | QItemSelectionModel::Rows);
    }
    updateCheckStatesFromSelection();
}

void CoursePage::restoreSelectionByIds(const QStringList &ids)
{
    if (!m_table || ids.isEmpty()) {
        return;
    }
    QSet<QString> wanted;
    for (const QString &id : ids) {
        wanted.insert(id);
    }
    QSet<int> rows;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *item = m_table->item(row, IdColumn);
        if (item && wanted.contains(item->text())) {
            rows.insert(row);
        }
    }
    applySelectedRows(rows);
}

void CoursePage::handleCheckColumnClick(int row, Qt::KeyboardModifiers modifiers)
{
    if (!m_table || !m_table->selectionModel()) {
        return;
    }
    QSet<int> selected = selectedRowNumbers();
    if (modifiers & Qt::ShiftModifier) {
        if (m_anchorRow < 0 || m_anchorRow >= m_table->rowCount()) {
            m_anchorRow = row;
        }
        const int first = qMin(m_anchorRow, row);
        const int last = qMax(m_anchorRow, row);
        for (int r = first; r <= last; ++r) {
            selected.insert(r);
        }
    } else {
        if (selected.contains(row)) {
            selected.remove(row);
        } else {
            selected.insert(row);
        }
        m_anchorRow = row;
    }
    applySelectedRows(selected);
    m_table->setCurrentCell(row, IdColumn, QItemSelectionModel::NoUpdate);
    m_table->setFocus(Qt::MouseFocusReason);
}

void CoursePage::updateCheckStatesFromSelection()
{
    if (!m_table || !m_table->selectionModel()) {
        return;
    }
    m_updatingChecks = true;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        QTableWidgetItem *item = m_table->item(row, CheckColumn);
        if (!item) {
            continue;
        }
        const Qt::CheckState state =
            m_table->selectionModel()->isRowSelected(row, QModelIndex())
            ? Qt::Checked
            : Qt::Unchecked;
        if (item->checkState() != state) {
            item->setCheckState(state);
        }
    }
    m_updatingChecks = false;
    updateCountLabel();
}

void CoursePage::onItemChanged(QTableWidgetItem *item)
{
    if (m_populating || m_updatingChecks || !item || !m_table
        || !m_table->selectionModel() || item->column() != CheckColumn) {
        return;
    }
    // 键盘空格等途径直接切换勾选状态时，同步到行选择。
    const QModelIndex index = m_table->model()->index(item->row(), IdColumn);
    const QItemSelectionModel::SelectionFlags flags =
        item->checkState() == Qt::Checked
        ? (QItemSelectionModel::Select | QItemSelectionModel::Rows)
        : (QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
    m_table->selectionModel()->select(index, flags);
    updateCheckStatesFromSelection();
}

void CoursePage::updateCountLabel()
{
    if (!m_countLabel || !m_table) {
        return;
    }
    const int total = m_table->rowCount();
    const int selected = selectedRowNumbers().size();
    if (selected > 0) {
        m_countLabel->setText(
            QStringLiteral("共 %1 门课程，已选 %2 门").arg(total).arg(selected));
    } else {
        m_countLabel->setText(QStringLiteral("共 %1 门课程").arg(total));
    }
}

void CoursePage::setMultiSelectMode(bool enabled)
{
    if (!m_table) {
        return;
    }

    QItemSelectionModel *selection = m_table->selectionModel();
    QModelIndexList selectedRows;
    if (selection) {
        selectedRows = selection->selectedRows(CheckColumn);
    }

    m_adjustingColumns = true;
    m_table->setColumnHidden(CheckColumn, !enabled);
    m_adjustingColumns = false;
    m_table->setSelectionMode(enabled
                                  ? QAbstractItemView::ExtendedSelection
                                  : QAbstractItemView::SingleSelection);
    m_anchorRow = -1;
    m_toggleSelectionRow = -1;

    // 退出多选时只保留一个选中项，避免隐藏复选框后仍处于多行选中状态。
    if (!enabled && selection && selectedRows.size() > 1) {
        const int keepRow = selectedRows.first().row();
        m_table->clearSelection();
        m_table->selectRow(keepRow);
    }

    updateCheckStatesFromSelection();
    updateCountLabel();
}

void CoursePage::clearSearch()
{
    if (!m_searchEdit) {
        return;
    }
    if (!m_searchEdit->text().isEmpty()) {
        // textChanged 会触发 refresh。
        m_searchEdit->clear();
    } else {
        refresh();
    }
    m_searchEdit->setFocus();
}

void CoursePage::addCourse()
{
    if (!m_session || !Permissions::canEditCourses(*m_session)) {
        return;
    }
    if (!m_store) {
        showWarning(this, QStringLiteral("新增课程"),
                    QStringLiteral("数据层不可用，无法新增课程"));
        return;
    }

    CourseDialog dialog(
        CourseDialog::Mode::Add,
        Course(),
        [this](const Course &course, QString *error) {
            return m_store->addCourse(course, error);
        },
        this);
    dialog.exec();
}

void CoursePage::editSelectedCourse()
{
    if (!m_session || !Permissions::canEditCourses(*m_session)) {
        return;
    }
    if (!m_store) {
        showWarning(this, QStringLiteral("编辑课程"),
                    QStringLiteral("数据层不可用，无法编辑课程"));
        return;
    }

    const QStringList ids = selectedCourseIds();
    if (ids.isEmpty()) {
        showInformation(this, QStringLiteral("编辑课程"),
                        QStringLiteral("请先在表格中选择要编辑的课程"));
        return;
    }
    if (ids.size() > 1) {
        showInformation(this, QStringLiteral("编辑课程"),
                        QStringLiteral("请只选择一门课程进行编辑"));
        return;
    }

    const QString id = ids.first();
    const Course *course = m_store->findCourse(id);
    if (!course) {
        showWarning(this, QStringLiteral("编辑课程"),
                    QStringLiteral("未找到课程号：%1").arg(id));
        refresh();
        return;
    }

    const Course initial = *course;
    CourseDialog dialog(
        CourseDialog::Mode::Edit,
        initial,
        [this](const Course &updated, QString *error) {
            return m_store->updateCourse(updated, error);
        },
        this);
    dialog.exec();
}

void CoursePage::deleteSelectedCourses()
{
    if (!m_session || !Permissions::canEditCourses(*m_session)) {
        return;
    }
    if (!m_store) {
        showWarning(this, QStringLiteral("删除课程"),
                    QStringLiteral("数据层不可用，无法删除课程"));
        return;
    }

    const QStringList ids = selectedCourseIds();
    if (ids.isEmpty()) {
        showInformation(this, QStringLiteral("删除课程"),
                        QStringLiteral("请先在表格中选择要删除的课程"));
        return;
    }

    QStringList lines;
    for (const QString &id : ids) {
        const Course *course = m_store->findCourse(id);
        lines.append(course
                         ? QStringLiteral("%1  %2").arg(course->id, course->name)
                         : id);
    }

    QString confirmText;
    if (ids.size() == 1) {
        const Course *course = m_store->findCourse(ids.first());
        const QString label = course
            ? QStringLiteral("%1（%2）").arg(course->id, course->name)
            : ids.first();
        confirmText = QStringLiteral("确定要删除课程 %1 吗？").arg(label);
    } else {
        confirmText = QStringLiteral("确定要删除选中的 %1 门课程吗？\n\n%2")
                          .arg(ids.size())
                          .arg(lines.join(QLatin1Char('\n')));
    }

    if (!confirmAction(this, QStringLiteral("删除课程"), confirmText,
                       QStringLiteral("删除"))) {
        return;
    }

    int removedCount = 0;
    QStringList failures;
    for (const QString &id : ids) {
        QString error;
        if (m_store->removeCourse(id, &error)) {
            ++removedCount;
        } else {
            failures.append(QStringLiteral("%1：%2").arg(id, error));
        }
    }

    if (!failures.isEmpty()) {
        QString text;
        if (removedCount > 0) {
            text = QStringLiteral("已删除 %1 门课程。\n").arg(removedCount);
        }
        text += QStringLiteral("以下 %1 门课程未能删除：\n%2")
                    .arg(failures.size())
                    .arg(failures.join(QLatin1Char('\n')));
        showWarning(this, QStringLiteral("删除课程"), text);
    }
}

QString CoursePage::chooseImportExcelFile()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("importCoursesDialog"));
    dialog.setWindowTitle(QStringLiteral("导入课程 Excel"));
    dialog.setModal(true);
    dialog.setMinimumWidth(640);

    auto *layout = new QVBoxLayout(&dialog);
    auto *heading = new QLabel(QStringLiteral("请按以下行列格式准备 .xlsx 文件："), &dialog);
    heading->setStyleSheet(QStringLiteral("font-weight: bold;"));
    layout->addWidget(heading);

    auto *hint = new QLabel(kImportFormatHint, &dialog);
    hint->setObjectName(QStringLiteral("importFormatHintLabel"));
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(hint);

    auto *note = new QLabel(
        QStringLiteral("只读取 .xlsx 的第一张工作表；第 1 行为表头，第 2 行起为数据。"),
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
            QStringLiteral("选择课程 Excel 文件"),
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

void CoursePage::importCoursesFromExcel()
{
    if (!m_session || !Permissions::canEditCourses(*m_session)) {
        return;
    }
    if (!m_store) {
        showWarning(this, QStringLiteral("导入课程"),
                    QStringLiteral("数据层不可用，无法导入课程"));
        return;
    }

    const QString filePath = chooseImportExcelFile();
    if (filePath.isEmpty()) {
        // 取消或关闭文件对话框：不改数据。
        return;
    }
    importCoursesFromFile(filePath);
}

bool CoursePage::importCoursesFromFile(const QString &filePath)
{
    if (!m_session || !Permissions::canEditCourses(*m_session)) {
        return false;
    }
    if (!m_store) {
        showWarning(this, QStringLiteral("导入课程"),
                    QStringLiteral("数据层不可用，无法导入课程"));
        return false;
    }

    std::vector<Course> records;
    QString parseError;
    if (!parseCourseWorkbook(filePath, &records, &parseError)) {
        showWarning(this, QStringLiteral("导入课程失败"), parseError);
        return false;
    }

    int inserted = 0;
    int updated = 0;
    int errorIndex = -1;
    QString error;
    if (!m_store->importCourses(records, &inserted, &updated,
                                &errorIndex, &error)) {
        QString message = error;
        if (errorIndex >= 0) {
            message = QStringLiteral("第 %1 行：%2")
                          .arg(errorIndex + 2)
                          .arg(error);
        }
        if (message.trimmed().isEmpty()) {
            message = QStringLiteral("导入课程失败");
        }
        showWarning(this, QStringLiteral("导入课程失败"), message);
        return false;
    }

    showInformation(this, QStringLiteral("导入课程完成"),
                    QStringLiteral("新增 %1 条、更新 %2 条")
                        .arg(inserted)
                        .arg(updated));
    return true;
}
