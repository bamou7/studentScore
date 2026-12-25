#include "scorepage.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QMetaType>
#include <QMouseEvent>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVariant>
#include <QVector>
#include <QVBoxLayout>

#include <xlsxcellrange.h>
#include <xlsxdocument.h>
#include <xlsxworksheet.h>

#include <cmath>

namespace {

constexpr double kMinScore = 0.0;
constexpr double kMaxScore = 100.0;
constexpr int kScoreColumnCount = 9;

QString formatNumber(double value)
{
    return QString::number(value, 'f', 2);
}

QDoubleSpinBox *createScoreSpin(QWidget *parent)
{
    auto *spin = new QDoubleSpinBox(parent);
    spin->setRange(kMinScore, kMaxScore);
    spin->setDecimals(2);
    spin->setSingleStep(1.0);
    spin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    spin->setMinimumWidth(80);
    return spin;
}

QTableWidgetItem *createCell(const QString &text, Qt::Alignment alignment)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

QString labelForStudent(const Student *student, const QString &fallbackId)
{
    return student
        ? QStringLiteral("%1 %2").arg(student->id, student->name)
        : fallbackId;
}

QString labelForCourse(const Course *course, const QString &fallbackId)
{
    return course
        ? QStringLiteral("%1 %2").arg(course->id, course->name)
        : fallbackId;
}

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

QStringList scoreImportHeaders()
{
    return {
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("平时"),
        QStringLiteral("实验"),
        QStringLiteral("期中"),
        QStringLiteral("期末"),
        QStringLiteral("总评"),
    };
}

QString expectedScoreImportHeader()
{
    return QStringLiteral(
        "学号 | 姓名 | 课程号 | 课程名 | 平时 | 实验 | 期中 | 期末 | 总评");
}

QString withExpectedScoreImportHeader(const QString &message)
{
    return message + QStringLiteral("\n期望表头：")
        + expectedScoreImportHeader();
}

QString scoreHeaderError(const QString &reason)
{
    return QStringLiteral("第 1 行表头错误：%1\n期望表头：%2")
        .arg(reason, expectedScoreImportHeader());
}

QString scoreRowError(int row, int columnIndex, const QString &reason)
{
    return QStringLiteral("第 %1 行，“%2”：%3")
        .arg(row)
        .arg(scoreImportHeaders().value(columnIndex))
        .arg(reason);
}

// 文本列按去除首尾空白后的文本读取。纯数字单元格只是转成不丢精度的文本，
// 不会把学号/课程号转成整数，因此 QXlsx 导出写入的字符串前导零会保留。
QString importedCellText(const QVariant &value)
{
    if (!value.isValid() || value.isNull()) {
        return QString();
    }
    const int typeId = value.typeId();
    if (typeId == QMetaType::QString) {
        return value.toString().trimmed();
    }
    if (typeId == QMetaType::Double || typeId == QMetaType::Float) {
        const double number = value.toDouble();
        if (!std::isfinite(number)) {
            return QString();
        }
        if (std::trunc(number) == number && std::fabs(number) < 1e15) {
            return QString::number(number, 'f', 0);
        }
        return QString::number(number, 'g', 15);
    }
    if (typeId == QMetaType::Int || typeId == QMetaType::UInt
        || typeId == QMetaType::LongLong
        || typeId == QMetaType::ULongLong) {
        return QString::number(value.toLongLong());
    }
    return value.toString().trimmed();
}

// 数值列接受数值单元格，也接受去掉首尾空白后能完整解析为有限数字的文本；
// 百分号、中文、日期/布尔等非数值内容一律拒绝。
bool importedCellNumber(const QVariant &value, double *number)
{
    if (!number || !value.isValid() || value.isNull()) {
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
            return false;
        }
        parsed = text.toDouble(&ok);
        break;
    }
    default:
        return false;
    }

    if (!ok || !std::isfinite(parsed)) {
        return false;
    }
    *number = parsed;
    return true;
}

// 读取第一张工作表并完成整文件校验。任何错误只写入 error，不修改 store。
bool parseScoreImportFile(const DataStore &store,
                          const QString &filePath,
                          std::vector<ScoreRecord> *records,
                          QString *error)
{
    if (!records || !error) {
        return false;
    }
    records->clear();
    error->clear();

    const QFileInfo info(filePath);
    if (info.suffix().compare(QStringLiteral("xlsx"), Qt::CaseInsensitive) != 0) {
        *error = QStringLiteral("仅支持 Excel 工作簿（.xlsx）文件。");
        return false;
    }
    if (!info.exists() || !info.isFile()) {
        *error = QStringLiteral("所选文件不存在或无法读取：%1")
            .arg(QDir::toNativeSeparators(filePath));
        return false;
    }

    QXlsx::Document document(filePath);
    if (!document.isLoadPackage()) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("无法读取 Excel 文件：文件损坏、已加密或不是有效的 .xlsx 工作簿。"));
        return false;
    }
    if (document.sheetNames().isEmpty()) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("Excel 工作簿为空，没有可读取的工作表。"));
        return false;
    }
    if (!document.selectSheet(0) || !document.currentWorksheet()) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("无法读取第一张工作表：工作表为空或类型不受支持。"));
        return false;
    }

    QXlsx::Worksheet *sheet = document.currentWorksheet();
    const QXlsx::CellRange range = sheet->dimension();
    if (!range.isValid() || range.lastRow() < 1) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("Excel 工作表为空：没有表头和数据行。"));
        return false;
    }

    const int lastRow = range.lastRow();
    const int lastColumn = range.lastColumn();
    const QStringList headers = scoreImportHeaders();

    // 第 1 行表头：前 9 列必须与约定完全一致，只忽略首尾空白。
    for (int index = 0; index < kScoreColumnCount; ++index) {
        const QString actual =
            importedCellText(sheet->read(1, index + 1));
        if (actual.isEmpty()) {
            *error = scoreHeaderError(
                QStringLiteral("缺少列或表头不完整：第 %1 列应为“%2”，实际为空")
                    .arg(index + 1)
                    .arg(headers.at(index)));
            return false;
        }
        if (actual != headers.at(index)) {
            *error = scoreHeaderError(
                QStringLiteral("表头列名或顺序不符：第 %1 列应为“%2”，实际为“%3”")
                    .arg(index + 1)
                    .arg(headers.at(index), actual));
            return false;
        }
    }
    for (int column = kScoreColumnCount + 1; column <= lastColumn; ++column) {
        const QString actual = importedCellText(sheet->read(1, column));
        if (!actual.isEmpty()) {
            *error = scoreHeaderError(
                QStringLiteral("表头多出列：第 %1 列为“%2”，成绩表只允许 9 列")
                    .arg(column)
                    .arg(actual));
            return false;
        }
    }

    if (lastRow < 2) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("没有数据行：第 2 行起每行 1 条成绩记录，9 列均必填。"));
        return false;
    }

    for (int row = 2; row <= lastRow; ++row) {
        // 9 列之外不允许出现任何非空数据。
        for (int column = kScoreColumnCount + 1; column <= lastColumn; ++column) {
            const QString extra = importedCellText(sheet->read(row, column));
            if (!extra.isEmpty()) {
                *error = withExpectedScoreImportHeader(
                    QStringLiteral("第 %1 行，第 %2 列：存在多余数据“%3”；成绩表只允许 9 列（%4）")
                        .arg(row)
                        .arg(column)
                        .arg(extra, expectedScoreImportHeader()));
                return false;
            }
        }

        QVariant values[kScoreColumnCount];
        QString texts[kScoreColumnCount];
        bool allBlank = true;
        int firstBlank = -1;
        for (int index = 0; index < kScoreColumnCount; ++index) {
            values[index] = sheet->read(row, index + 1);
            texts[index] = importedCellText(values[index]);
            if (texts[index].isEmpty()) {
                if (firstBlank < 0) {
                    firstBlank = index;
                }
            } else {
                allBlank = false;
            }
        }

        if (allBlank) {
            *error = withExpectedScoreImportHeader(
                QStringLiteral("第 %1 行，“学号”：数据行为空（空白行），9 列均必填。")
                    .arg(row));
            return false;
        }
        if (firstBlank >= 0) {
            *error = withExpectedScoreImportHeader(
                QStringLiteral("第 %1 行，“%2”：单元格为空或缺失，9 列均必填。")
                    .arg(row)
                    .arg(headers.at(firstBlank)));
            return false;
        }

        const QString studentId = texts[0];
        const QString studentName = texts[1];
        const QString courseId = texts[2];
        const QString courseName = texts[3];

        const Student *student = store.findStudent(studentId);
        if (!student) {
            *error = scoreRowError(
                row, 0,
                QStringLiteral("学号“%1”不存在，请先录入学生（导入不会自动创建）")
                    .arg(studentId));
            return false;
        }
        const Course *course = store.findCourse(courseId);
        if (!course) {
            *error = scoreRowError(
                row, 2,
                QStringLiteral("课程号“%1”不存在，请先录入课程（导入不会自动创建）")
                    .arg(courseId));
            return false;
        }
        if (studentName != student->name) {
            *error = scoreRowError(
                row, 1,
                QStringLiteral("姓名“%1”与学号“%2”对应的学生姓名“%3”不一致")
                    .arg(studentName, studentId, student->name));
            return false;
        }
        if (courseName != course->name) {
            *error = scoreRowError(
                row, 3,
                QStringLiteral("课程名“%1”与课程号“%2”对应的课程名“%3”不一致")
                    .arg(courseName, courseId, course->name));
            return false;
        }

        ScoreRecord record;
        record.studentId = studentId;
        record.courseId = courseId;
        double *targets[] = {
            &record.usual,
            &record.lab,
            &record.midterm,
            &record.finalExam,
        };
        for (int offset = 0; offset < 4; ++offset) {
            const int columnIndex = 4 + offset;
            double value = 0.0;
            if (!importedCellNumber(values[columnIndex], &value)) {
                *error = scoreRowError(
                    row, columnIndex,
                    QStringLiteral("不是有效数字（成绩必须为 0–100 的数值）"));
                return false;
            }
            if (value < kMinScore || value > kMaxScore) {
                *error = scoreRowError(
                    row, columnIndex,
                    QStringLiteral("成绩必须在 0–100 之间（当前为 %1）")
                        .arg(importedCellText(values[columnIndex])));
                return false;
            }
            *targets[offset] = value;
        }

        double fileTotal = 0.0;
        if (!importedCellNumber(values[8], &fileTotal)) {
            *error = scoreRowError(
                row, 8,
                QStringLiteral("不是有效数字（总评必须为数值）"));
            return false;
        }
        // 总评不写入 DataStore，只与系统按当前课程权重重算后的两位小数显示值比较。
        const QString expectedText =
            formatNumber(store.totalScore(record));
        const QString fileText = formatNumber(fileTotal);
        if (expectedText != fileText) {
            *error = scoreRowError(
                row, 8,
                QStringLiteral("与系统按当前课程权重重算的结果不一致（文件值 %1，系统重算 %2）")
                    .arg(fileText, expectedText));
            return false;
        }

        records->push_back(record);
    }

    if (records->empty()) {
        *error = withExpectedScoreImportHeader(
            QStringLiteral("没有可导入的成绩记录。"));
        return false;
    }
    return true;
}

} // namespace

ScorePage::ScorePage(DataStore *store,
                     const UserSession &session,
                     QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_session(&session)
{
    setObjectName(QStringLiteral("scorePage"));

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);

    // 与学生管理、课程管理一致的操作工具栏：新增、导入、编辑、多选、删除。
    auto *toolbarLayout = new QHBoxLayout();
    toolbarLayout->setSpacing(8);
    m_addButton = new QPushButton(QStringLiteral("新增"), this);
    m_addButton->setObjectName(QStringLiteral("addScoreButton"));
    m_addButton->setToolTip(
        QStringLiteral("切换到尚未录入成绩的学生与课程组合，准备录入一条新成绩"));
    m_importButton = new QPushButton(QStringLiteral("导入"), this);
    m_importButton->setObjectName(QStringLiteral("importScoresButton"));
    m_importButton->setToolTip(
        QStringLiteral("从 .xlsx 工作簿的第一张工作表导入成绩"));
    // v2.4 后续：导入统一移到主窗口“数据 → 导入数据”菜单，本页不再显示导入按钮。
    m_importButton->hide();
    m_editButton = new QPushButton(QStringLiteral("编辑"), this);
    m_editButton->setObjectName(QStringLiteral("editScoreButton"));
    m_editButton->setToolTip(
        QStringLiteral("将成绩记录表中选中的一条记录载入上方编辑区，修改后点击“保存”"));
    m_multiSelectButton = new QPushButton(QStringLiteral("多选"), this);
    m_multiSelectButton->setObjectName(QStringLiteral("multiSelectButton"));
    m_multiSelectButton->setCheckable(true);
    m_multiSelectButton->setToolTip(
        QStringLiteral("开启后可在成绩记录表中多选记录，配合“删除”批量删除"));
    m_deleteButton = new QPushButton(QStringLiteral("删除"), this);
    m_deleteButton->setObjectName(QStringLiteral("scoreDeleteButton"));
    m_deleteButton->setToolTip(
        QStringLiteral("删除成绩记录表中选中的成绩；未选择表格行时删除当前学生和课程的成绩"));
    toolbarLayout->addWidget(m_addButton);
    toolbarLayout->addWidget(m_editButton);
    toolbarLayout->addWidget(m_multiSelectButton);
    toolbarLayout->addWidget(m_deleteButton);
    toolbarLayout->addStretch(1);
    rootLayout->addLayout(toolbarLayout);

    // ---------------- 成绩录入 ----------------
    auto *entryGroup = new QGroupBox(QStringLiteral("成绩录入"), this);
    entryGroup->setObjectName(QStringLiteral("scoreEntryGroup"));
    auto *entryLayout = new QVBoxLayout(entryGroup);
    entryLayout->setSpacing(8);

    m_studentCombo = new QComboBox(entryGroup);
    m_studentCombo->setObjectName(QStringLiteral("scoreStudentCombo"));
    m_studentCombo->setSizeAdjustPolicy(
        QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_studentCombo->setMinimumContentsLength(12);
    m_studentCombo->setMinimumWidth(180);

    m_courseCombo = new QComboBox(entryGroup);
    m_courseCombo->setObjectName(QStringLiteral("scoreCourseCombo"));
    m_courseCombo->setSizeAdjustPolicy(
        QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_courseCombo->setMinimumContentsLength(12);
    m_courseCombo->setMinimumWidth(180);

    auto *selectionLayout = new QHBoxLayout();
    selectionLayout->setSpacing(6);
    selectionLayout->addWidget(new QLabel(QStringLiteral("学生："), entryGroup));
    selectionLayout->addWidget(m_studentCombo, 1);
    selectionLayout->addSpacing(12);
    selectionLayout->addWidget(new QLabel(QStringLiteral("课程："), entryGroup));
    selectionLayout->addWidget(m_courseCombo, 1);
    entryLayout->addLayout(selectionLayout);

    m_usualSpin = createScoreSpin(entryGroup);
    m_usualSpin->setObjectName(QStringLiteral("scoreUsualSpin"));
    m_labSpin = createScoreSpin(entryGroup);
    m_labSpin->setObjectName(QStringLiteral("scoreLabSpin"));
    m_midtermSpin = createScoreSpin(entryGroup);
    m_midtermSpin->setObjectName(QStringLiteral("scoreMidtermSpin"));
    m_finalSpin = createScoreSpin(entryGroup);
    m_finalSpin->setObjectName(QStringLiteral("scoreFinalSpin"));

    auto *inputLayout = new QHBoxLayout();
    inputLayout->setSpacing(6);
    inputLayout->addWidget(new QLabel(QStringLiteral("平时："), entryGroup));
    inputLayout->addWidget(m_usualSpin, 1);
    inputLayout->addWidget(new QLabel(QStringLiteral("实验："), entryGroup));
    inputLayout->addWidget(m_labSpin, 1);
    inputLayout->addWidget(new QLabel(QStringLiteral("期中："), entryGroup));
    inputLayout->addWidget(m_midtermSpin, 1);
    inputLayout->addWidget(new QLabel(QStringLiteral("期末："), entryGroup));
    inputLayout->addWidget(m_finalSpin, 1);
    entryLayout->addLayout(inputLayout);

    m_totalLabel = new QLabel(QStringLiteral("—"), entryGroup);
    m_totalLabel->setObjectName(QStringLiteral("scoreTotalLabel"));
    m_totalLabel->setMinimumWidth(70);
    m_totalLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    QFont totalFont = m_totalLabel->font();
    totalFont.setBold(true);
    m_totalLabel->setFont(totalFont);

    m_weightLabel = new QLabel(entryGroup);
    m_weightLabel->setObjectName(QStringLiteral("scoreWeightLabel"));

    auto *totalLayout = new QHBoxLayout();
    totalLayout->setSpacing(6);
    totalLayout->addWidget(new QLabel(QStringLiteral("总评："), entryGroup));
    totalLayout->addWidget(m_totalLabel);
    totalLayout->addSpacing(16);
    totalLayout->addWidget(m_weightLabel, 1);
    entryLayout->addLayout(totalLayout);

    m_hintLabel = new QLabel(entryGroup);
    m_hintLabel->setObjectName(QStringLiteral("scoreHintLabel"));
    m_hintLabel->setVisible(false);

    m_saveButton = new QPushButton(QStringLiteral("保存"), entryGroup);
    m_saveButton->setObjectName(QStringLiteral("scoreSaveButton"));
    m_saveButton->setToolTip(
        QStringLiteral("保存当前学生和课程的成绩；已有记录时更新，否则新增"));

    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(6);
    actionLayout->addWidget(m_hintLabel, 1);
    actionLayout->addWidget(m_saveButton);
    entryLayout->addLayout(actionLayout);

    m_feedbackLabel = new QLabel(entryGroup);
    m_feedbackLabel->setObjectName(QStringLiteral("scoreFeedbackLabel"));
    m_feedbackLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    entryLayout->addWidget(m_feedbackLabel);

    // ---------------- 成绩记录 ----------------
    auto *tableGroup = new QGroupBox(QStringLiteral("成绩记录"), this);
    tableGroup->setObjectName(QStringLiteral("scoreTableGroup"));
    auto *tableLayout = new QVBoxLayout(tableGroup);
    tableLayout->setSpacing(6);

    m_tableSummaryLabel = new QLabel(tableGroup);
    m_tableSummaryLabel->setObjectName(QStringLiteral("scoreTableSummaryLabel"));

    m_table = new QTableWidget(0, 9, tableGroup);
    m_table->setObjectName(QStringLiteral("scoreTable"));
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("平时"),
        QStringLiteral("实验"),
        QStringLiteral("期中"),
        QStringLiteral("期末"),
        QStringLiteral("总评"),
    });
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    QHeaderView *header = m_table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(true);
    connect(header, &QHeaderView::sectionResized, this,
            [this](int logicalIndex, int, int) {
                if (!m_adjustingColumns
                    && (QApplication::mouseButtons() & Qt::LeftButton)
                    && logicalIndex != m_table->columnCount() - 1) {
                    m_userAdjustedColumns = true;
                }
            });

    tableLayout->addWidget(m_tableSummaryLabel);
    tableLayout->addWidget(m_table, 1);

    rootLayout->addWidget(entryGroup);
    rootLayout->addWidget(tableGroup, 1);

    connect(m_studentCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ScorePage::handleSelectionChanged);
    connect(m_courseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ScorePage::handleSelectionChanged);
    connect(m_usualSpin,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &ScorePage::handleValueChanged);
    connect(m_labSpin,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &ScorePage::handleValueChanged);
    connect(m_midtermSpin,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &ScorePage::handleValueChanged);
    connect(m_finalSpin,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &ScorePage::handleValueChanged);
    connect(m_addButton, &QPushButton::clicked,
            this, &ScorePage::newScore);
    connect(m_editButton, &QPushButton::clicked,
            this, &ScorePage::editSelectedScore);
    connect(m_multiSelectButton, &QPushButton::toggled,
            this, &ScorePage::setMultiSelectMode);
    connect(m_saveButton, &QPushButton::clicked,
            this, &ScorePage::saveScore);
    connect(m_deleteButton, &QPushButton::clicked,
            this, &ScorePage::deleteScore);
    connect(m_importButton, &QPushButton::clicked,
            this, &ScorePage::importScores);
    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, [this]() {
        updateTableSummary();
        updateControlsState();
    });
    m_table->viewport()->installEventFilter(this);

    if (!canEditScores()) {
        entryGroup->setTitle(QStringLiteral("成绩查看（只读）"));
        m_addButton->hide();
        m_editButton->hide();
        m_multiSelectButton->hide();
        m_saveButton->hide();
        m_deleteButton->hide();
        m_importButton->hide();
        m_addButton->setEnabled(false);
        m_editButton->setEnabled(false);
        m_multiSelectButton->setEnabled(false);
        m_saveButton->setEnabled(false);
        m_deleteButton->setEnabled(false);
        m_importButton->setEnabled(false);
        for (QDoubleSpinBox *spin :
             { m_usualSpin, m_labSpin, m_midtermSpin, m_finalSpin }) {
            spin->setReadOnly(true);
            spin->setButtonSymbols(QAbstractSpinBox::NoButtons);
        }
    }

    if (m_store) {
        connect(m_store, &DataStore::changed, this, &ScorePage::refresh);
    }

    refresh();
}

bool ScorePage::canEditScores() const
{
    return m_session && Permissions::canEditScores(*m_session);
}

QString ScorePage::currentStudentId() const
{
    return m_studentCombo ? m_studentCombo->currentData().toString()
                          : QString();
}

QString ScorePage::currentCourseId() const
{
    return m_courseCombo ? m_courseCombo->currentData().toString()
                         : QString();
}

void ScorePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        if (!m_userAdjustedColumns) {
            fitColumnsToContents();
        }
    });
}

void ScorePage::fitColumnsToContents()
{
    if (!m_table) {
        return;
    }
    m_adjustingColumns = true;
    for (int column = 0; column < m_table->columnCount() - 1; ++column) {
        m_table->resizeColumnToContents(column);
        m_table->setColumnWidth(
            column, qMax(m_table->columnWidth(column),
                         measuredColumnWidth(m_table, column)));
    }
    m_adjustingColumns = false;
}

bool ScorePage::eventFilter(QObject *watched, QEvent *event)
{
    if (!m_table || watched != m_table->viewport()) {
        return QWidget::eventFilter(watched, event);
    }

    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease) {
        return QWidget::eventFilter(watched, event);
    }

    auto *mouseEvent = static_cast<QMouseEvent *>(event);
    if (mouseEvent->button() != Qt::LeftButton) {
        return QWidget::eventFilter(watched, event);
    }

    const QModelIndex index =
        m_table->indexAt(mouseEvent->position().toPoint());
    if (type == QEvent::MouseButtonPress) {
        m_toggleSelectionRow = -1;
        const QModelIndexList selected =
            m_table->selectionModel()->selectedRows();
        if (mouseEvent->modifiers() == Qt::NoModifier
            && index.isValid() && selected.size() == 1
            && selected.first().row() == index.row()) {
            m_toggleSelectionRow = index.row();
        }
        return QWidget::eventFilter(watched, event);
    }

    const bool clearAgain = m_toggleSelectionRow >= 0
        && mouseEvent->modifiers() == Qt::NoModifier
        && index.isValid() && index.row() == m_toggleSelectionRow;
    m_toggleSelectionRow = -1;
    if (clearAgain) {
        m_table->clearSelection();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void ScorePage::refresh()
{
    populateSelectors();
    loadSelectedScore();
    updateTable();
    updateControlsState();
}

void ScorePage::populateSelectors()
{
    const QString previousStudent = currentStudentId();
    const QString previousCourse = currentCourseId();

    const QSignalBlocker studentBlocker(m_studentCombo);
    const QSignalBlocker courseBlocker(m_courseCombo);

    m_studentCombo->clear();
    m_courseCombo->clear();

    if (m_store) {
        for (const Student &student : m_store->students()) {
            m_studentCombo->addItem(
                QStringLiteral("%1 %2").arg(student.id, student.name),
                student.id);
        }
        for (const Course &course : m_store->courses()) {
            m_courseCombo->addItem(
                QStringLiteral("%1 %2").arg(course.id, course.name),
                course.id);
        }
    }

    // 尽量保留当前选中的学生和课程；记录已删除时回退到第一项。
    const int studentIndex = m_studentCombo->findData(previousStudent);
    if (studentIndex >= 0) {
        m_studentCombo->setCurrentIndex(studentIndex);
    } else if (m_studentCombo->count() > 0) {
        m_studentCombo->setCurrentIndex(0);
    }

    const int courseIndex = m_courseCombo->findData(previousCourse);
    if (courseIndex >= 0) {
        m_courseCombo->setCurrentIndex(courseIndex);
    } else if (m_courseCombo->count() > 0) {
        m_courseCombo->setCurrentIndex(0);
    }
}

void ScorePage::loadSelectedScore()
{
    ScoreRecord score;
    const QString studentId = currentStudentId();
    const QString courseId = currentCourseId();
    if (m_store && !studentId.isEmpty() && !courseId.isEmpty()) {
        if (const ScoreRecord *existing =
                m_store->findScore(studentId, courseId)) {
            score = *existing;
        }
    }

    const QSignalBlocker usualBlocker(m_usualSpin);
    const QSignalBlocker labBlocker(m_labSpin);
    const QSignalBlocker midtermBlocker(m_midtermSpin);
    const QSignalBlocker finalBlocker(m_finalSpin);

    m_usualSpin->setValue(score.usual);
    m_labSpin->setValue(score.lab);
    m_midtermSpin->setValue(score.midterm);
    m_finalSpin->setValue(score.finalExam);

    updateTotalPreview();
}

void ScorePage::handleSelectionChanged()
{
    loadSelectedScore();
    updateControlsState();
    m_feedbackLabel->clear();
}

void ScorePage::handleValueChanged()
{
    updateTotalPreview();
}

void ScorePage::updateTotalPreview()
{
    const QString studentId = currentStudentId();
    const QString courseId = currentCourseId();
    if (!m_store || studentId.isEmpty() || courseId.isEmpty()) {
        m_totalLabel->setText(QStringLiteral("—"));
        m_weightLabel->clear();
        return;
    }

    ScoreRecord score;
    score.studentId = studentId;
    score.courseId = courseId;
    score.usual = m_usualSpin->value();
    score.lab = m_labSpin->value();
    score.midterm = m_midtermSpin->value();
    score.finalExam = m_finalSpin->value();

    m_totalLabel->setText(formatNumber(m_store->totalScore(score)));

    if (const Course *course = m_store->findCourse(courseId)) {
        m_weightLabel->setText(
            QStringLiteral("权重：平时 %1% · 实验 %2% · 期中 %3% · 期末 %4%")
                .arg(formatNumber(course->usualWeight),
                     formatNumber(course->labWeight),
                     formatNumber(course->midtermWeight),
                     formatNumber(course->finalWeight)));
    } else {
        m_weightLabel->clear();
    }
}

void ScorePage::updateTable()
{
    m_table->setRowCount(0);

    int row = 0;
    if (m_store) {
        for (const ScoreRecord &score : m_store->scores()) {
            m_table->insertRow(row);

            const Student *student = m_store->findStudent(score.studentId);
            const Course *course = m_store->findCourse(score.courseId);

            m_table->setItem(
                row, 0,
                createCell(score.studentId,
                           Qt::AlignLeft | Qt::AlignVCenter));
            m_table->setItem(
                row, 1,
                createCell(student ? student->name : QString(),
                           Qt::AlignLeft | Qt::AlignVCenter));
            m_table->setItem(
                row, 2,
                createCell(score.courseId,
                           Qt::AlignLeft | Qt::AlignVCenter));
            m_table->setItem(
                row, 3,
                createCell(course ? course->name : QString(),
                           Qt::AlignLeft | Qt::AlignVCenter));
            m_table->setItem(
                row, 4,
                createCell(formatNumber(score.usual),
                           Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(
                row, 5,
                createCell(formatNumber(score.lab),
                           Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(
                row, 6,
                createCell(formatNumber(score.midterm),
                           Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(
                row, 7,
                createCell(formatNumber(score.finalExam),
                           Qt::AlignRight | Qt::AlignVCenter));
            m_table->setItem(
                row, 8,
                createCell(formatNumber(m_store->totalScore(score)),
                           Qt::AlignRight | Qt::AlignVCenter));
            ++row;
        }
    }

    updateTableSummary();

    // 默认按内容适配各列，最后一列仍自动拉伸；用户拖动过列宽后不覆盖。
    if (!m_userAdjustedColumns) {
        fitColumnsToContents();
    }
}

void ScorePage::updateTableSummary()
{
    if (!m_tableSummaryLabel || !m_table) {
        return;
    }
    const int total = m_table->rowCount();
    const int selected = m_table->selectionModel()
        ? m_table->selectionModel()->selectedRows().size()
        : 0;
    if (total == 0) {
        m_tableSummaryLabel->setText(QStringLiteral("暂无成绩记录"));
    } else if (selected > 0) {
        m_tableSummaryLabel->setText(
            QStringLiteral("共 %1 条成绩记录　｜　已选 %2 条")
                .arg(total)
                .arg(selected));
    } else {
        m_tableSummaryLabel->setText(
            QStringLiteral("共 %1 条成绩记录").arg(total));
    }
}

void ScorePage::updateControlsState()
{
    const bool hasStore = m_store != nullptr;
    const bool hasStudents = hasStore && m_studentCombo->count() > 0;
    const bool hasCourses = hasStore && m_courseCombo->count() > 0;
    const bool ready = hasStore && hasStudents && hasCourses;

    for (QDoubleSpinBox *spin :
         { m_usualSpin, m_labSpin, m_midtermSpin, m_finalSpin }) {
        spin->setEnabled(ready);
        spin->setReadOnly(!canEditScores());
    }
    const bool editable = canEditScores();
    m_saveButton->setEnabled(editable && ready);
    m_importButton->setEnabled(editable);
    m_addButton->setEnabled(editable && ready);
    m_multiSelectButton->setEnabled(editable);

    const bool hasRecord = ready
        && m_store->findScore(currentStudentId(), currentCourseId()) != nullptr;
    const QModelIndexList selectedRows =
        m_table && m_table->selectionModel()
            ? m_table->selectionModel()->selectedRows()
            : QModelIndexList();
    m_editButton->setEnabled(editable && selectedRows.size() == 1);
    m_deleteButton->setEnabled(editable && (hasRecord || !selectedRows.isEmpty()));

    QString hint;
    if (!editable) {
        hint = QStringLiteral("当前身份仅可查看成绩，不能录入或删除。");
    } else if (!hasStore) {
        hint = QStringLiteral("数据未初始化");
    } else if (!hasStudents && !hasCourses) {
        hint = QStringLiteral("请先录入学生和课程");
    } else if (!hasStudents) {
        hint = QStringLiteral("请先录入学生");
    } else if (!hasCourses) {
        hint = QStringLiteral("请先录入课程");
    }
    m_hintLabel->setText(hint);
    m_hintLabel->setVisible(!hint.isEmpty());
}

void ScorePage::newScore()
{
    if (!m_store || !canEditScores()) {
        return;
    }
    if (m_multiSelectButton->isChecked()) {
        m_multiSelectButton->setChecked(false);
    }

    // “新增”切到第一个尚未录入成绩的学生课程组合；已有记录仍通过“编辑”进入。
    QString targetStudentId;
    QString targetCourseId;
    for (int studentIndex = 0;
         studentIndex < m_studentCombo->count() && targetStudentId.isEmpty();
         ++studentIndex) {
        const QString studentId =
            m_studentCombo->itemData(studentIndex).toString();
        for (int courseIndex = 0; courseIndex < m_courseCombo->count();
             ++courseIndex) {
            const QString courseId =
                m_courseCombo->itemData(courseIndex).toString();
            if (studentId.isEmpty() || courseId.isEmpty()) {
                continue;
            }
            if (!m_store->findScore(studentId, courseId)) {
                targetStudentId = studentId;
                targetCourseId = courseId;
                break;
            }
        }
    }

    if (targetStudentId.isEmpty() || targetCourseId.isEmpty()) {
        m_feedbackLabel->setText(
            QStringLiteral("所有学生与课程的成绩都已录入；请选择已有记录并点击“编辑”修改。"));
        return;
    }

    m_table->clearSelection();
    const int studentIndex = m_studentCombo->findData(targetStudentId);
    const int courseIndex = m_courseCombo->findData(targetCourseId);
    if (studentIndex < 0 || courseIndex < 0) {
        return;
    }
    {
        const QSignalBlocker studentBlocker(m_studentCombo);
        const QSignalBlocker courseBlocker(m_courseCombo);
        m_studentCombo->setCurrentIndex(studentIndex);
        m_courseCombo->setCurrentIndex(courseIndex);
    }
    loadSelectedScore();
    updateControlsState();
    m_feedbackLabel->setText(
        QStringLiteral("新增成绩：请填写四项成绩后点击“保存”。"));
    m_usualSpin->setFocus();
}

void ScorePage::editSelectedScore()
{
    if (!m_store || !canEditScores() || !m_table->selectionModel()) {
        return;
    }
    const QModelIndexList selected =
        m_table->selectionModel()->selectedRows();
    if (selected.size() != 1) {
        m_feedbackLabel->setText(
            QStringLiteral("请先在成绩记录表中选择一条记录，再点击“编辑”。"));
        return;
    }

    const int row = selected.first().row();
    const QTableWidgetItem *studentItem = m_table->item(row, 0);
    const QTableWidgetItem *courseItem = m_table->item(row, 2);
    const QString studentId = studentItem ? studentItem->text() : QString();
    const QString courseId = courseItem ? courseItem->text() : QString();
    if (studentId.isEmpty() || courseId.isEmpty()
        || !m_store->findScore(studentId, courseId)) {
        refresh();
        return;
    }

    if (m_multiSelectButton->isChecked()) {
        m_multiSelectButton->setChecked(false);
    }
    const int studentIndex = m_studentCombo->findData(studentId);
    const int courseIndex = m_courseCombo->findData(courseId);
    if (studentIndex < 0 || courseIndex < 0) {
        return;
    }
    {
        const QSignalBlocker studentBlocker(m_studentCombo);
        const QSignalBlocker courseBlocker(m_courseCombo);
        m_studentCombo->setCurrentIndex(studentIndex);
        m_courseCombo->setCurrentIndex(courseIndex);
    }
    loadSelectedScore();
    updateControlsState();

    const Student *student = m_store->findStudent(studentId);
    const Course *course = m_store->findCourse(courseId);
    m_feedbackLabel->setText(
        QStringLiteral("正在编辑 %1 / %2 的成绩，修改后点击“保存”。")
            .arg(labelForStudent(student, studentId),
                 labelForCourse(course, courseId)));
    m_usualSpin->setFocus();
}

void ScorePage::setMultiSelectMode(bool enabled)
{
    if (!m_table) {
        return;
    }
    m_multiSelectMode = enabled;
    m_toggleSelectionRow = -1;
    QModelIndexList selected;
    if (m_table->selectionModel()) {
        selected = m_table->selectionModel()->selectedRows();
    }
    m_table->setSelectionMode(enabled
                                  ? QAbstractItemView::ExtendedSelection
                                  : QAbstractItemView::SingleSelection);
    if (!enabled && selected.size() > 1) {
        const int keepRow = selected.first().row();
        m_table->clearSelection();
        m_table->selectRow(keepRow);
    }
    updateTableSummary();
    updateControlsState();
}

void ScorePage::saveScore()
{
    if (!m_store || !canEditScores()) {
        return;
    }

    const QString studentId = currentStudentId();
    const QString courseId = currentCourseId();
    if (studentId.isEmpty() || courseId.isEmpty()) {
        QMessageBox::warning(
            this, QStringLiteral("无法保存"),
            QStringLiteral("请先录入并选择学生和课程。"));
        return;
    }

    ScoreRecord score;
    score.studentId = studentId;
    score.courseId = courseId;
    score.usual = m_usualSpin->value();
    score.lab = m_labSpin->value();
    score.midterm = m_midtermSpin->value();
    score.finalExam = m_finalSpin->value();

    QString error;
    if (!m_store->setScore(score, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("保存失败"),
            QStringLiteral("成绩保存失败：\n%1").arg(error));
        return;
    }

    // setScore 成功会发出 changed()，这里再显式刷新一次，确保列表立即更新。
    refresh();

    const Student *student = m_store->findStudent(studentId);
    const Course *course = m_store->findCourse(courseId);
    m_feedbackLabel->setText(
        QStringLiteral("已保存 %1 / %2 的成绩。")
            .arg(labelForStudent(student, studentId),
                 labelForCourse(course, courseId)));
}

void ScorePage::deleteScore()
{
    if (!m_store || !canEditScores()) {
        return;
    }

    struct ScoreTarget
    {
        QString studentId;
        QString courseId;
    };
    QVector<ScoreTarget> targets;

    // 表格中选中了记录时，删除选中的记录（多选模式可一次选多条）。
    if (m_table && m_table->selectionModel()) {
        const QModelIndexList selected =
            m_table->selectionModel()->selectedRows();
        for (const QModelIndex &index : selected) {
            const QTableWidgetItem *studentItem = m_table->item(index.row(), 0);
            const QTableWidgetItem *courseItem = m_table->item(index.row(), 2);
            if (!studentItem || !courseItem) {
                continue;
            }
            targets.push_back({ studentItem->text(), courseItem->text() });
        }
    }

    // 没有选中表格行时沿用原行为：删除当前学生与课程组合的成绩。
    if (targets.isEmpty()) {
        const QString studentId = currentStudentId();
        const QString courseId = currentCourseId();
        if (studentId.isEmpty() || courseId.isEmpty()) {
            QMessageBox::warning(
                this, QStringLiteral("无法删除"),
                QStringLiteral("请先选择学生和课程，或在成绩记录表中选择要删除的记录。"));
            return;
        }
        if (!m_store->findScore(studentId, courseId)) {
            QMessageBox::warning(
                this, QStringLiteral("无法删除"),
                QStringLiteral("当前学生和课程没有成绩记录。"));
            return;
        }
        targets.push_back({ studentId, courseId });
    }

    QString confirmText;
    if (targets.size() == 1) {
        const Student *student = m_store->findStudent(targets.first().studentId);
        const Course *course = m_store->findCourse(targets.first().courseId);
        confirmText =
            QStringLiteral("确定要删除 %1 在课程 %2 的成绩记录吗？")
                .arg(labelForStudent(student, targets.first().studentId),
                     labelForCourse(course, targets.first().courseId));
    } else {
        confirmText = QStringLiteral("确定要删除选中的 %1 条成绩记录吗？")
                          .arg(targets.size());
    }

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, QStringLiteral("确认删除"), confirmText,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    int removedCount = 0;
    QStringList failures;
    for (const ScoreTarget &target : targets) {
        QString error;
        if (m_store->removeScore(target.studentId, target.courseId, &error)) {
            ++removedCount;
        } else {
            failures.append(
                QStringLiteral("%1 / %2：%3")
                    .arg(target.studentId, target.courseId,
                         error.isEmpty() ? QStringLiteral("删除失败") : error));
        }
    }

    refresh();
    if (!failures.isEmpty()) {
        QString message = QStringLiteral("以下成绩记录未能删除：\n%1")
                              .arg(failures.join(QLatin1Char('\n')));
        if (removedCount > 0) {
            message.prepend(QStringLiteral("已删除 %1 条成绩记录。\n")
                                .arg(removedCount));
        }
        QMessageBox::warning(this, QStringLiteral("删除失败"), message);
        m_feedbackLabel->setText(
            QStringLiteral("已删除 %1 条成绩记录，%2 条删除失败。")
                .arg(removedCount)
                .arg(failures.size()));
        return;
    }

    if (removedCount == 1) {
        const Student *student = m_store->findStudent(targets.first().studentId);
        const Course *course = m_store->findCourse(targets.first().courseId);
        m_feedbackLabel->setText(
            QStringLiteral("已删除 %1 / %2 的成绩。")
                .arg(labelForStudent(student, targets.first().studentId),
                     labelForCourse(course, targets.first().courseId)));
    } else {
        m_feedbackLabel->setText(
            QStringLiteral("已删除 %1 条成绩记录。").arg(removedCount));
    }
}

QString ScorePage::chooseImportFile()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("importScoresDialog"));
    dialog.setWindowTitle(QStringLiteral("导入成绩 Excel"));
    dialog.setModal(true);
    dialog.setMinimumWidth(680);

    auto *layout = new QVBoxLayout(&dialog);
    auto *heading = new QLabel(QStringLiteral("请按以下行列格式准备 .xlsx 文件："), &dialog);
    heading->setStyleSheet(QStringLiteral("font-weight: bold;"));
    layout->addWidget(heading);

    auto *hint = new QLabel(
        QStringLiteral("第1行表头：学号 | 姓名 | 课程号 | 课程名 | 平时 | 实验 | 期中 | 期末 | 总评\n"
                       "第2行起：每行1条成绩记录，9列均必填；四项成绩范围0–100\n"
                       "总评必须等于系统按当前课程权重重算的结果（两位小数）\n"
                       "示例：20260001 | 张三 | C001 | C++程序设计 | 80 | 85 | 70 | 90 | 83.00"),
        &dialog);
    hint->setObjectName(QStringLiteral("importFormatHintLabel"));
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(hint);

    auto *note = new QLabel(
        QStringLiteral("只读取 .xlsx 的第一张工作表；查询统计导出的“成绩明细”工作簿可直接导入。"
                       "导入前请确认学号、姓名、课程号、课程名与系统现有记录一致。"),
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
            QStringLiteral("选择成绩 Excel 文件"),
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

void ScorePage::importScores()
{
    // 按钮已按权限隐藏；槽函数开头再次检查，防止只读身份通过其他途径触发导入。
    if (!m_store || !canEditScores()) {
        return;
    }

    const QString filePath = chooseImportFile();
    if (filePath.isEmpty()) {
        return;
    }

    std::vector<ScoreRecord> records;
    QString parseError;
    if (!parseScoreImportFile(*m_store, filePath, &records, &parseError)) {
        QMessageBox::warning(this, QStringLiteral("导入失败"), parseError);
        return;
    }

    int inserted = 0;
    int updated = 0;
    int errorIndex = -1;
    QString importError;
    if (!m_store->importScores(records, &inserted, &updated,
                               &errorIndex, &importError)) {
        const QString message = errorIndex >= 0
            ? QStringLiteral("第 %1 行：%2").arg(errorIndex + 2).arg(importError)
            : importError;
        QMessageBox::warning(this, QStringLiteral("导入失败"), message);
        return;
    }

    // importScores 成功会发出 changed() 并自动刷新；这里再刷新一次以确保列表立即更新。
    refresh();

    const QString summary =
        QStringLiteral("新增 %1 条、更新 %2 条").arg(inserted).arg(updated);
    m_feedbackLabel->setText(QStringLiteral("导入成功：") + summary);
    QMessageBox::information(this, QStringLiteral("导入成功"), summary);
}
