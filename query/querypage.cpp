#include "querypage.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <xlsxdocument.h>
#include <xlsxformat.h>
#include <xlsxzipreader_p.h>
#include <xlsxzipwriter_p.h>

#include <QApplication>
#include <QComboBox>
#include <QColor>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QSet>
#include <QFileDialog>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QShowEvent>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr double kExcellentLine = 90.0;
constexpr double kGoodLine = 80.0;
constexpr double kMediumLine = 70.0;
constexpr double kPassLine = 60.0;

QString formatScore(double value)
{
    return QString::number(value, 'f', 2);
}

QString formatPercent(int part, int total)
{
    if (total <= 0) {
        return QString();
    }
    return QStringLiteral("%1%").arg(
        QString::number(part * 100.0 / total, 'f', 2));
}

// 五级按总评原始值划分，固定 90 / 80 / 70 / 60，不先四舍五入，
// 也不随 WarningRule.passLine 变化。
int fixedGradeIndex(double total)
{
    if (total >= kExcellentLine) {
        return 0; // 优秀
    }
    if (total >= kGoodLine) {
        return 1; // 良好
    }
    if (total >= kMediumLine) {
        return 2; // 中等
    }
    if (total >= kPassLine) {
        return 3; // 及格
    }
    return 4; // 不及格
}

QTableWidgetItem *makeItem(const QString &text, Qt::Alignment alignment)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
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

void configureColumnAutoFit(QTableWidget *table,
                            QObject *context,
                            bool *adjusting,
                            bool *userAdjusted)
{
    QHeaderView *header = table->horizontalHeader();
    header->setSectionResizeMode(QHeaderView::Interactive);
    header->setStretchLastSection(true);
    QObject::connect(header, &QHeaderView::sectionResized, context,
                     [table, adjusting, userAdjusted](int logicalIndex, int, int) {
                         if (!*adjusting
                             && (QApplication::mouseButtons() & Qt::LeftButton)
                             && logicalIndex != table->columnCount() - 1) {
                             *userAdjusted = true;
                         }
    });
}

// QXlsx 1.5.1.1 的公开 API 没有冻结窗格/自动筛选；在它生成合法
// OOXML 工作簿之后，只对工作表 XML 补上这两个标准元素。
bool addFrozenHeaderAndAutoFilter(const QString &filePath, int lastRow)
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
        QByteArray("<autoFilter ref=\"A1:I")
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

} // namespace

QueryPage::QueryPage(DataStore *store,
                     const UserSession &session,
                     QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_session(&session)
{
    setObjectName(QStringLiteral("queryPage"));

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(8);

    rootLayout->addWidget(createFilterBar());

    m_emptyHintLabel = new QLabel(QStringLiteral("当前筛选条件下暂无成绩记录"), this);
    m_emptyHintLabel->setObjectName(QStringLiteral("emptyHintLabel"));
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setStyleSheet(QStringLiteral("color: #666666; padding: 8px;"));
    m_emptyHintLabel->setVisible(false);
    rootLayout->addWidget(m_emptyHintLabel);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("scoreTable"));
    m_table->setColumnCount(9);
    m_table->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("平时"),
        QStringLiteral("实验"),
        QStringLiteral("期中"),
        QStringLiteral("期末"),
        QStringLiteral("总评")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->verticalHeader()->setVisible(false);
    configureColumnAutoFit(m_table, this,
                           &m_adjustingScoreColumns,
                           &m_userAdjustedScoreColumns);
    m_table->viewport()->installEventFilter(this);
    rootLayout->addWidget(m_table, 3);

    rootLayout->addWidget(createStatisticsGroup());

    auto *lowerLayout = new QHBoxLayout();
    lowerLayout->setSpacing(8);
    lowerLayout->addWidget(createFailGroup(), 1);
    lowerLayout->addWidget(createDistributionGroup(), 1);
    lowerLayout->addWidget(createRankingGroup(), 1);
    rootLayout->addLayout(lowerLayout, 2);

    if (Permissions::isOwnDataOnly(session)) {
        // 学生视角：学生筛选只保留本人，且不展示可搜索其他学生的入口。
        m_studentFilter->setEnabled(false);
        m_studentFilter->setToolTip(QStringLiteral("只能查看本人数据"));
        m_searchEdit->hide();
    }

    if (m_store) {
        connect(m_store, &DataStore::changed, this, &QueryPage::refresh);
    }
    refresh();
}

void QueryPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        fitColumnsToContents();
    });
}

void QueryPage::fitColumnsToContents()
{
    const auto fitTable = [](QTableWidget *table,
                             bool &userAdjusted,
                             bool &adjusting) {
        if (!table || userAdjusted) {
            return;
        }
        adjusting = true;
        for (int column = 0; column < table->columnCount() - 1; ++column) {
            table->resizeColumnToContents(column);
            table->setColumnWidth(
                column, qMax(table->columnWidth(column),
                             measuredColumnWidth(table, column)));
        }
        adjusting = false;
    };

    fitTable(m_table, m_userAdjustedScoreColumns, m_adjustingScoreColumns);
    fitTable(m_failTable, m_userAdjustedFailColumns, m_adjustingFailColumns);
    fitTable(m_distributionTable,
             m_userAdjustedDistributionColumns,
             m_adjustingDistributionColumns);
    fitTable(m_rankTable, m_userAdjustedRankColumns, m_adjustingRankColumns);
}

bool QueryPage::eventFilter(QObject *watched, QEvent *event)
{
    QTableWidget *table = nullptr;
    if (m_table && watched == m_table->viewport()) {
        table = m_table;
    } else if (m_failTable && watched == m_failTable->viewport()) {
        table = m_failTable;
    } else if (m_distributionTable
               && watched == m_distributionTable->viewport()) {
        table = m_distributionTable;
    } else if (m_rankTable && watched == m_rankTable->viewport()) {
        table = m_rankTable;
    } else {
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
        table->indexAt(mouseEvent->position().toPoint());
    if (type == QEvent::MouseButtonPress) {
        m_toggleSelectionTable = nullptr;
        m_toggleSelectionRow = -1;
        const QModelIndexList selected =
            table->selectionModel()->selectedRows();
        if (mouseEvent->modifiers() == Qt::NoModifier
            && index.isValid() && selected.size() == 1
            && selected.first().row() == index.row()) {
            m_toggleSelectionTable = table;
            m_toggleSelectionRow = index.row();
        }
        return QWidget::eventFilter(watched, event);
    }

    const bool clearAgain = m_toggleSelectionTable == table
        && m_toggleSelectionRow >= 0
        && mouseEvent->modifiers() == Qt::NoModifier
        && index.isValid() && index.row() == m_toggleSelectionRow;
    m_toggleSelectionTable = nullptr;
    m_toggleSelectionRow = -1;
    if (clearAgain) {
        table->clearSelection();
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

QWidget *QueryPage::createFilterBar()
{
    auto *bar = new QWidget(this);
    auto *outerLayout = new QVBoxLayout(bar);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(4);

    auto *topRow = new QHBoxLayout();
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(8);

    auto *studentLabel = new QLabel(QStringLiteral("学生："), bar);
    m_studentFilter = new QComboBox(bar);
    m_studentFilter->setObjectName(QStringLiteral("studentFilterCombo"));
    m_studentFilter->setMinimumWidth(170);
    m_studentFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    auto *courseLabel = new QLabel(QStringLiteral("课程："), bar);
    m_courseFilter = new QComboBox(bar);
    m_courseFilter->setObjectName(QStringLiteral("courseFilterCombo"));
    m_courseFilter->setMinimumWidth(170);
    m_courseFilter->setSizeAdjustPolicy(QComboBox::AdjustToContents);

    m_searchEdit = new QLineEdit(bar);
    m_searchEdit->setObjectName(QStringLiteral("searchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("按姓名或学号快速搜索"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMinimumWidth(180);

    m_queryButton = new QPushButton(QStringLiteral("查询/刷新"), bar);
    m_queryButton->setObjectName(QStringLiteral("queryButton"));

    m_exportButton = new QPushButton(QStringLiteral("导出 Excel"), bar);
    m_exportButton->setObjectName(QStringLiteral("exportExcelButton"));
    // v2.4 后续：导出统一移到主窗口“数据 → 导出数据”菜单，本页不再显示导出按钮。
    m_exportButton->hide();

    topRow->addWidget(studentLabel);
    topRow->addWidget(m_studentFilter);
    topRow->addWidget(courseLabel);
    topRow->addWidget(m_courseFilter);
    topRow->addWidget(m_searchEdit, 1);
    topRow->addWidget(m_queryButton);

    auto *rangeRow = new QHBoxLayout();
    rangeRow->setContentsMargins(0, 0, 0, 0);
    rangeRow->setSpacing(6);

    auto *rangeLabel = new QLabel(QStringLiteral("总评区间："), bar);
    auto configureTotalSpin = [bar](QDoubleSpinBox *spin,
                                    const QString &objectName,
                                    double value) {
        spin->setObjectName(objectName);
        spin->setRange(0.0, 100.0);
        spin->setDecimals(2);
        spin->setSingleStep(1.0);
        spin->setValue(value);
        spin->setMinimumWidth(86);
        spin->setAlignment(Qt::AlignRight);
        spin->setToolTip(QStringLiteral("按课程总评原始值筛选，包含边界（0–100）"));
        spin->setParent(bar);
    };
    m_minTotalSpin = new QDoubleSpinBox(bar);
    configureTotalSpin(m_minTotalSpin,
                       QStringLiteral("minTotalSpinBox"), 0.0);
    m_maxTotalSpin = new QDoubleSpinBox(bar);
    configureTotalSpin(m_maxTotalSpin,
                       QStringLiteral("maxTotalSpinBox"), 100.0);

    auto *rangeToLabel = new QLabel(QStringLiteral("至"), bar);
    auto *rangeNoteLabel = new QLabel(QStringLiteral("（含边界，默认 0–100）"), bar);
    rangeNoteLabel->setStyleSheet(QStringLiteral("color: #555555;"));
    m_rangeHintLabel = new QLabel(QStringLiteral("最低分不能高于最高分，请调整总评区间"), bar);
    m_rangeHintLabel->setObjectName(QStringLiteral("rangeHintLabel"));
    m_rangeHintLabel->setStyleSheet(
        QStringLiteral("color: #b00020; font-weight: bold;"));
    m_rangeHintLabel->setVisible(false);

    rangeRow->addWidget(rangeLabel);
    rangeRow->addWidget(m_minTotalSpin);
    rangeRow->addWidget(rangeToLabel);
    rangeRow->addWidget(m_maxTotalSpin);
    rangeRow->addWidget(rangeNoteLabel);
    rangeRow->addWidget(m_rangeHintLabel);
    rangeRow->addStretch(1);

    outerLayout->addLayout(topRow);
    outerLayout->addLayout(rangeRow);

    connect(m_studentFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refreshResult(); });
    connect(m_courseFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refreshResult(); });
    connect(m_searchEdit, &QLineEdit::textChanged,
            this, [this](const QString &) { refreshResult(); });
    connect(m_minTotalSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { refreshResult(); });
    connect(m_maxTotalSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { refreshResult(); });
    connect(m_queryButton, &QPushButton::clicked, this, &QueryPage::refresh);
    connect(m_exportButton, &QPushButton::clicked, this, &QueryPage::exportExcel);

    return bar;
}

QWidget *QueryPage::createStatisticsGroup()
{
    auto *group = new QGroupBox(QStringLiteral("统计（当前筛选结果）"), this);
    auto *layout = new QGridLayout(group);
    layout->setHorizontalSpacing(8);
    layout->setVerticalSpacing(6);

    auto makeNameLabel = [group](const QString &text) {
        auto *label = new QLabel(text, group);
        label->setStyleSheet(QStringLiteral("color: #555555;"));
        return label;
    };
    auto makeValueLabel = [group](const QString &objectName) {
        auto *label = new QLabel(QStringLiteral("暂无成绩"), group);
        label->setObjectName(objectName);
        label->setStyleSheet(QStringLiteral("font-weight: bold;"));
        return label;
    };

    m_countLabel = makeValueLabel(QStringLiteral("countLabel"));
    m_averageLabel = makeValueLabel(QStringLiteral("averageLabel"));
    m_maxLabel = makeValueLabel(QStringLiteral("maxLabel"));
    m_minLabel = makeValueLabel(QStringLiteral("minLabel"));
    m_passRateLabel = makeValueLabel(QStringLiteral("passRateLabel"));

    layout->addWidget(makeNameLabel(QStringLiteral("记录数：")), 0, 0);
    layout->addWidget(m_countLabel, 0, 1);
    layout->addWidget(makeNameLabel(QStringLiteral("平均总评：")), 0, 2);
    layout->addWidget(m_averageLabel, 0, 3);
    layout->addWidget(makeNameLabel(QStringLiteral("最高总评：")), 0, 4);
    layout->addWidget(m_maxLabel, 0, 5);

    layout->addWidget(makeNameLabel(QStringLiteral("最低总评：")), 1, 0);
    layout->addWidget(m_minLabel, 1, 1);
    layout->addWidget(
        makeNameLabel(QStringLiteral("及格率（当前预警及格线）：")), 1, 2);
    layout->addWidget(m_passRateLabel, 1, 3);
    layout->setColumnStretch(5, 1);

    m_studentAverageLabel = new QLabel(QStringLiteral("学分加权平均分：—（请选择单个学生）"), group);
    m_studentAverageLabel->setObjectName(QStringLiteral("studentAverageLabel"));
    layout->addWidget(m_studentAverageLabel, 2, 0, 1, 6);

    return group;
}

QWidget *QueryPage::createFailGroup()
{
    auto *group = new QGroupBox(
        QStringLiteral("不及格记录（总评低于当前预警及格线）"), this);
    auto *layout = new QVBoxLayout(group);

    m_failHintLabel = new QLabel(QStringLiteral("暂无成绩"), group);
    m_failHintLabel->setObjectName(QStringLiteral("failHintLabel"));
    layout->addWidget(m_failHintLabel);

    m_failTable = new QTableWidget(group);
    m_failTable->setObjectName(QStringLiteral("failTable"));
    m_failTable->setColumnCount(4);
    m_failTable->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程"),
        QStringLiteral("总评")});
    m_failTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_failTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_failTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_failTable->setAlternatingRowColors(true);
    m_failTable->verticalHeader()->setVisible(false);
    configureColumnAutoFit(m_failTable, this,
                           &m_adjustingFailColumns,
                           &m_userAdjustedFailColumns);
    m_failTable->viewport()->installEventFilter(this);
    layout->addWidget(m_failTable);

    return group;
}

QWidget *QueryPage::createDistributionGroup()
{
    auto *group = new QGroupBox(QStringLiteral("五级分布（固定标准）"), this);
    group->setObjectName(QStringLiteral("distributionGroup"));
    auto *layout = new QVBoxLayout(group);

    m_distributionTable = new QTableWidget(group);
    m_distributionTable->setObjectName(QStringLiteral("distributionTable"));
    m_distributionTable->setColumnCount(4);
    m_distributionTable->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("等级"),
        QStringLiteral("总评范围"),
        QStringLiteral("记录数"),
        QStringLiteral("占比")});
    m_distributionTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_distributionTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_distributionTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_distributionTable->setAlternatingRowColors(true);
    m_distributionTable->verticalHeader()->setVisible(false);
    m_distributionTable->verticalHeader()->setDefaultSectionSize(26);
    configureColumnAutoFit(m_distributionTable, this,
                           &m_adjustingDistributionColumns,
                           &m_userAdjustedDistributionColumns);
    m_distributionTable->viewport()->installEventFilter(this);
    m_distributionTable->setMinimumHeight(190);

    const QStringList grades{
        QStringLiteral("优秀"),
        QStringLiteral("良好"),
        QStringLiteral("中等"),
        QStringLiteral("及格"),
        QStringLiteral("不及格")};
    const QStringList ranges{
        QStringLiteral("90 ≤ 总评 ≤ 100"),
        QStringLiteral("80 ≤ 总评 < 90"),
        QStringLiteral("70 ≤ 总评 < 80"),
        QStringLiteral("60 ≤ 总评 < 70"),
        QStringLiteral("0 ≤ 总评 < 60")};
    const Qt::Alignment leftAlign = Qt::AlignVCenter | Qt::AlignLeft;
    const Qt::Alignment rightAlign = Qt::AlignVCenter | Qt::AlignRight;
    m_distributionTable->setRowCount(grades.size());
    for (int row = 0; row < grades.size(); ++row) {
        m_distributionTable->setItem(row, 0, makeItem(grades.at(row), leftAlign));
        m_distributionTable->setItem(row, 1, makeItem(ranges.at(row), leftAlign));
        m_distributionTable->setItem(
            row, 2, makeItem(QStringLiteral("暂无成绩"), rightAlign));
        m_distributionTable->setItem(
            row, 3, makeItem(QStringLiteral("暂无成绩"), rightAlign));
    }
    layout->addWidget(m_distributionTable);

    return group;
}

QWidget *QueryPage::createRankingGroup()
{
    auto *group = new QGroupBox(QStringLiteral("学生排名（当前筛选结果）"), this);
    group->setObjectName(QStringLiteral("rankingGroup"));
    auto *layout = new QVBoxLayout(group);

    m_rankHintLabel = new QLabel(QStringLiteral("暂无成绩"), group);
    m_rankHintLabel->setObjectName(QStringLiteral("rankHintLabel"));
    layout->addWidget(m_rankHintLabel);

    m_rankTable = new QTableWidget(group);
    m_rankTable->setObjectName(QStringLiteral("rankTable"));
    m_rankTable->setColumnCount(4);
    m_rankTable->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("排名"),
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("筛选内加权平均分")});
    if (QTableWidgetItem *headerItem = m_rankTable->horizontalHeaderItem(3)) {
        headerItem->setToolTip(
            QStringLiteral("按当前筛选结果内的课程总评与课程学分加权平均；"
                           "同分同名次，同分按学号升序"));
    }
    m_rankTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_rankTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_rankTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_rankTable->setAlternatingRowColors(true);
    m_rankTable->verticalHeader()->setVisible(false);
    configureColumnAutoFit(m_rankTable, this,
                           &m_adjustingRankColumns,
                           &m_userAdjustedRankColumns);
    m_rankTable->viewport()->installEventFilter(this);
    m_rankTable->setMinimumHeight(140);
    layout->addWidget(m_rankTable);

    return group;
}

void QueryPage::refresh()
{
    if (!m_studentFilter || !m_courseFilter) {
        return;
    }

    rebuildFilters();
    refreshResult();
}

void QueryPage::rebuildFilters()
{
    if (!m_store) {
        return;
    }

    const bool ownOnly = m_session
        && Permissions::isOwnDataOnly(*m_session);
    const QString currentStudent = m_studentFilter->currentData().toString();
    const QString currentCourse = m_courseFilter->currentData().toString();

    m_studentFilter->blockSignals(true);
    m_studentFilter->clear();
    if (ownOnly) {
        // 学生视角只放入本人，不暴露其他学生选项。
        const QString selfId = m_session->userId;
        const Student *self = m_store->findStudent(selfId);
        m_studentFilter->addItem(
            self ? QStringLiteral("%1  %2").arg(self->id, self->name)
                 : QStringLiteral("当前学生"),
            selfId);
        m_studentFilter->setCurrentIndex(0);
    } else {
        m_studentFilter->addItem(QStringLiteral("全部学生"), QString());
        for (const Student &student : m_store->students()) {
            m_studentFilter->addItem(
                QStringLiteral("%1  %2").arg(student.id, student.name), student.id);
        }
        const int studentIndex = currentStudent.isEmpty()
            ? 0
            : m_studentFilter->findData(currentStudent);
        m_studentFilter->setCurrentIndex(studentIndex >= 0 ? studentIndex : 0);
    }
    m_studentFilter->blockSignals(false);

    m_courseFilter->blockSignals(true);
    m_courseFilter->clear();
    m_courseFilter->addItem(QStringLiteral("全部课程"), QString());
    if (ownOnly) {
        // 学生视角的课程筛选只列出本人已有成绩的课程。
        QSet<QString> added;
        for (const ScoreRecord &score : m_store->scoresOfStudent(m_session->userId)) {
            if (added.contains(score.courseId)) {
                continue;
            }
            const Course *course = m_store->findCourse(score.courseId);
            if (!course) {
                continue;
            }
            m_courseFilter->addItem(
                QStringLiteral("%1  %2").arg(course->id, course->name), course->id);
            added.insert(course->id);
        }
    } else {
        for (const Course &course : m_store->courses()) {
            m_courseFilter->addItem(
                QStringLiteral("%1  %2").arg(course.id, course.name), course.id);
        }
    }
    const int courseIndex = currentCourse.isEmpty()
        ? 0
        : m_courseFilter->findData(currentCourse);
    m_courseFilter->setCurrentIndex(courseIndex >= 0 ? courseIndex : 0);
    m_courseFilter->blockSignals(false);
}

void QueryPage::refreshResult()
{
    if (!m_store || !m_table) {
        return;
    }

    // 学生视角强制限定为本人学号，即使筛选控件状态被改动也不能越权。
    const QString studentId = (m_session
                                  && Permissions::isOwnDataOnly(*m_session))
        ? m_session->userId
        : (m_studentFilter ? m_studentFilter->currentData().toString()
                           : QString());
    const QString courseId = m_courseFilter
        ? m_courseFilter->currentData().toString()
        : QString();
    const QString keyword = m_searchEdit ? m_searchEdit->text().trimmed() : QString();
    const double minTotal = m_minTotalSpin ? m_minTotalSpin->value() : 0.0;
    const double maxTotal = m_maxTotalSpin ? m_maxTotalSpin->value() : 100.0;
    const bool rangeInvalid = minTotal > maxTotal;
    if (m_rangeHintLabel) {
        m_rangeHintLabel->setVisible(rangeInvalid);
    }

    m_rows.clear();
    if (!rangeInvalid) {
        for (const ScoreRecord &score : m_store->scores()) {
            if (!studentId.isEmpty() && score.studentId != studentId) {
                continue;
            }
            if (!courseId.isEmpty() && score.courseId != courseId) {
                continue;
            }

            const Student *student = m_store->findStudent(score.studentId);
            const Course *course = m_store->findCourse(score.courseId);

            if (!keyword.isEmpty()) {
                const bool idMatch = score.studentId.contains(keyword, Qt::CaseInsensitive);
                const bool nameMatch = student
                    && student->name.contains(keyword, Qt::CaseInsensitive);
                if (!idMatch && !nameMatch) {
                    continue;
                }
            }

            const double total = m_store->totalScore(score);
            if (total < minTotal || total > maxTotal) {
                continue;
            }

            Entry entry;
            entry.studentId = score.studentId;
            entry.studentName = student ? student->name : QStringLiteral("（未知学生）");
            entry.courseId = score.courseId;
            entry.courseName = course ? course->name : QStringLiteral("（未知课程）");
            entry.usual = score.usual;
            entry.lab = score.lab;
            entry.midterm = score.midterm;
            entry.finalExam = score.finalExam;
            entry.total = total;
            entry.credit = course ? course->credit : 0.0;
            m_rows.append(entry);
        }
    }

    m_table->setUpdatesEnabled(false);
    m_table->setRowCount(m_rows.size());
    const Qt::Alignment textAlign = Qt::AlignVCenter | Qt::AlignLeft;
    const Qt::Alignment numberAlign = Qt::AlignVCenter | Qt::AlignRight;
    for (int row = 0; row < m_rows.size(); ++row) {
        const Entry &entry = m_rows.at(row);
        m_table->setItem(row, 0, makeItem(entry.studentId, textAlign));
        m_table->setItem(row, 1, makeItem(entry.studentName, textAlign));
        m_table->setItem(row, 2, makeItem(entry.courseId, textAlign));
        m_table->setItem(row, 3, makeItem(entry.courseName, textAlign));
        m_table->setItem(row, 4, makeItem(formatScore(entry.usual), numberAlign));
        m_table->setItem(row, 5, makeItem(formatScore(entry.lab), numberAlign));
        m_table->setItem(row, 6, makeItem(formatScore(entry.midterm), numberAlign));
        m_table->setItem(row, 7, makeItem(formatScore(entry.finalExam), numberAlign));
        m_table->setItem(row, 8, makeItem(formatScore(entry.total), numberAlign));
    }
    m_table->setUpdatesEnabled(true);

    const int recordCount = m_rows.size();
    m_emptyHintLabel->setVisible(recordCount == 0);
    m_emptyHintLabel->setText(
        rangeInvalid
            ? QStringLiteral("最低分不能高于最高分，请调整总评区间")
            : QStringLiteral("当前筛选条件下暂无成绩记录"));
    m_countLabel->setText(QString::number(recordCount));

    const double passLine = m_store->warningRule().passLine;
    if (recordCount == 0) {
        m_averageLabel->setText(QStringLiteral("暂无成绩"));
        m_maxLabel->setText(QStringLiteral("暂无成绩"));
        m_minLabel->setText(QStringLiteral("暂无成绩"));
        m_passRateLabel->setText(QStringLiteral("暂无成绩"));
    } else {
        double sum = 0.0;
        double highest = m_rows.first().total;
        double lowest = m_rows.first().total;
        int passCount = 0;
        for (const Entry &entry : m_rows) {
            sum += entry.total;
            if (entry.total > highest) {
                highest = entry.total;
            }
            if (entry.total < lowest) {
                lowest = entry.total;
            }
            if (entry.total >= passLine) {
                ++passCount;
            }
        }
        m_averageLabel->setText(formatScore(sum / recordCount));
        m_maxLabel->setText(formatScore(highest));
        m_minLabel->setText(formatScore(lowest));
        m_passRateLabel->setText(
            QStringLiteral("%1%").arg(
                QString::number(passCount * 100.0 / recordCount, 'f', 2)));
    }

    m_failTable->setUpdatesEnabled(false);
    int failCount = 0;
    for (const Entry &entry : m_rows) {
        if (entry.total < passLine) {
            ++failCount;
        }
    }
    m_failTable->setRowCount(failCount);
    int failRow = 0;
    for (const Entry &entry : m_rows) {
        if (entry.total >= passLine) {
            continue;
        }
        m_failTable->setItem(failRow, 0, makeItem(entry.studentId, textAlign));
        m_failTable->setItem(failRow, 1, makeItem(entry.studentName, textAlign));
        m_failTable->setItem(failRow, 2,
                             makeItem(entry.courseId + QStringLiteral("  ") + entry.courseName,
                                      textAlign));
        m_failTable->setItem(failRow, 3, makeItem(formatScore(entry.total), numberAlign));
        ++failRow;
    }
    m_failTable->setUpdatesEnabled(true);

    if (recordCount == 0) {
        m_failHintLabel->setText(QStringLiteral("暂无成绩"));
    } else if (failCount == 0) {
        m_failHintLabel->setText(QStringLiteral("本次查询结果中没有不及格记录"));
    } else {
        m_failHintLabel->setText(QStringLiteral("共 %1 条不及格记录").arg(failCount));
    }

    refreshDistribution();
    refreshRanking();

    // 默认按内容适配前几列，最后一列保持自动拉伸；用户拖动后保持手动列宽。
    fitColumnsToContents();

    updateStudentAverage(studentId);
}

void QueryPage::refreshDistribution()
{
    if (!m_distributionTable) {
        return;
    }

    int counts[5] = {0, 0, 0, 0, 0};
    for (const Entry &entry : m_rows) {
        ++counts[fixedGradeIndex(entry.total)];
    }
    const int recordCount = m_rows.size();
    const Qt::Alignment rightAlign = Qt::AlignVCenter | Qt::AlignRight;

    m_distributionTable->setUpdatesEnabled(false);
    for (int row = 0; row < 5; ++row) {
        const QString countText = recordCount == 0
            ? QStringLiteral("暂无成绩")
            : QString::number(counts[row]);
        const QString percentText = recordCount == 0
            ? QStringLiteral("暂无成绩")
            : formatPercent(counts[row], recordCount);

        QTableWidgetItem *countItem = m_distributionTable->item(row, 2);
        if (!countItem) {
            countItem = makeItem(countText, rightAlign);
            m_distributionTable->setItem(row, 2, countItem);
        } else {
            countItem->setText(countText);
            countItem->setTextAlignment(rightAlign);
        }
        QTableWidgetItem *percentItem = m_distributionTable->item(row, 3);
        if (!percentItem) {
            percentItem = makeItem(percentText, rightAlign);
            m_distributionTable->setItem(row, 3, percentItem);
        } else {
            percentItem->setText(percentText);
            percentItem->setTextAlignment(rightAlign);
        }
    }
    m_distributionTable->setUpdatesEnabled(true);
}

void QueryPage::refreshRanking()
{
    if (!m_rankTable || !m_rankHintLabel) {
        return;
    }

    struct Aggregate
    {
        QString studentName;
        double weightedSum = 0.0;
        double credits = 0.0;
    };
    struct RankRow
    {
        QString studentId;
        QString studentName;
        QString averageText;
        double shownAverage = 0.0;
        int rank = 0;
    };

    // 排名只使用当前 m_rows（已应用全部筛选条件）里的记录与课程学分。
    QMap<QString, Aggregate> aggregates;
    for (const Entry &entry : m_rows) {
        if (entry.credit <= 0.0) {
            continue;
        }
        Aggregate &aggregate = aggregates[entry.studentId];
        if (aggregate.studentName.isEmpty()) {
            aggregate.studentName = entry.studentName;
        }
        aggregate.weightedSum += entry.total * entry.credit;
        aggregate.credits += entry.credit;
    }

    QVector<RankRow> ranking;
    ranking.reserve(aggregates.size());
    for (auto it = aggregates.cbegin(); it != aggregates.cend(); ++it) {
        if (it->credits <= 0.0) {
            continue;
        }
        RankRow row;
        row.studentId = it.key();
        row.studentName = it->studentName;
        row.averageText = formatScore(it->weightedSum / it->credits);
        // 同分判定以界面上保留两位小数的显示值为准。
        row.shownAverage = row.averageText.toDouble();
        ranking.append(row);
    }

    std::sort(ranking.begin(), ranking.end(),
              [](const RankRow &left, const RankRow &right) {
                  if (left.shownAverage != right.shownAverage) {
                      return left.shownAverage > right.shownAverage;
                  }
                  return left.studentId < right.studentId;
              });

    int currentRank = 0;
    for (int index = 0; index < ranking.size(); ++index) {
        if (index == 0
            || ranking.at(index).shownAverage
                != ranking.at(index - 1).shownAverage) {
            currentRank = index + 1;
        }
        ranking[index].rank = currentRank;
    }

    const Qt::Alignment textAlign = Qt::AlignVCenter | Qt::AlignLeft;
    const Qt::Alignment numberAlign = Qt::AlignVCenter | Qt::AlignRight;
    m_rankTable->setUpdatesEnabled(false);
    m_rankTable->setRowCount(ranking.size());
    for (int row = 0; row < ranking.size(); ++row) {
        const RankRow &item = ranking.at(row);
        m_rankTable->setItem(row, 0, makeItem(QString::number(item.rank), numberAlign));
        m_rankTable->setItem(row, 1, makeItem(item.studentId, textAlign));
        m_rankTable->setItem(row, 2, makeItem(item.studentName, textAlign));
        m_rankTable->setItem(row, 3, makeItem(item.averageText, numberAlign));
    }
    m_rankTable->setUpdatesEnabled(true);

    if (ranking.isEmpty()) {
        m_rankHintLabel->setText(QStringLiteral("暂无成绩"));
    } else {
        m_rankHintLabel->setText(
            QStringLiteral("共 %1 名学生（同分同名次，同分按学号升序）")
                .arg(ranking.size()));
    }
}

void QueryPage::updateStudentAverage(const QString &studentId)
{
    if (!m_studentAverageLabel || !m_store) {
        return;
    }

    if (studentId.isEmpty()) {
        m_studentAverageLabel->setText(
            QStringLiteral("学分加权平均分：—（请选择单个学生）"));
        return;
    }

    const Student *student = m_store->findStudent(studentId);
    const QString who = student
        ? QStringLiteral("%1 %2").arg(student->id, student->name)
        : studentId;

    const double average = m_store->studentAverage(studentId);
    if (average < 0.0) {
        m_studentAverageLabel->setText(
            QStringLiteral("学分加权平均分：暂无成绩（%1）").arg(who));
        return;
    }

    m_studentAverageLabel->setText(
        QStringLiteral("学分加权平均分：%1（%2）").arg(formatScore(average), who));
}

void QueryPage::exportExcel()
{
    if (!m_store) {
        return;
    }

    if (m_rows.isEmpty()) {
        const bool rangeInvalid = m_minTotalSpin && m_maxTotalSpin
            && m_minTotalSpin->value() > m_maxTotalSpin->value();
        QMessageBox::information(this,
                                 QStringLiteral("导出查询结果"),
                                 rangeInvalid
                                     ? QStringLiteral("总评区间无效：最低分不能高于最高分。\n"
                                                      "当前没有可导出的成绩记录。")
                                     : QStringLiteral("当前没有可导出的成绩记录。"));
        return;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("导出查询结果"),
        QStringLiteral("成绩查询结果.xlsx"),
        QStringLiteral("Excel 工作簿 (*.xlsx)"));
    if (filePath.isEmpty()) {
        return;
    }
    if (!filePath.endsWith(QStringLiteral(".xlsx"), Qt::CaseInsensitive)) {
        filePath += QStringLiteral(".xlsx");
    }

    QXlsx::Document document;
    if (!document.addSheet(QStringLiteral("成绩明细"))) {
        QMessageBox::warning(
            this,
            QStringLiteral("导出失败"),
            QStringLiteral("无法创建 Excel 工作簿：\n%1")
                .arg(QDir::toNativeSeparators(filePath)));
        return;
    }
    document.setDocumentProperty(QStringLiteral("title"),
                                 QStringLiteral("成绩查询结果"));
    document.setDocumentProperty(QStringLiteral("creator"),
                                 QStringLiteral("studentScore"));
    QXlsx::Worksheet *sheet = document.currentWorksheet();
    if (!sheet) {
        QMessageBox::warning(
            this,
            QStringLiteral("导出失败"),
            QStringLiteral("无法创建 Excel 工作表：\n%1")
                .arg(QDir::toNativeSeparators(filePath)));
        return;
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

    QXlsx::Format scoreFormat;
    scoreFormat.setNumberFormat(QStringLiteral("0.00"));
    scoreFormat.setHorizontalAlignment(QXlsx::Format::AlignHCenter);
    scoreFormat.setVerticalAlignment(QXlsx::Format::AlignVCenter);
    scoreFormat.setBorderStyle(QXlsx::Format::BorderThin);

    const QStringList headers{
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("平时"),
        QStringLiteral("实验"),
        QStringLiteral("期中"),
        QStringLiteral("期末"),
        QStringLiteral("总评")};
    bool ok = true;
    for (int column = 0; column < headers.size(); ++column) {
        ok = sheet->writeString(1, column + 1, headers.at(column), headerFormat)
            && ok;
    }
    document.setRowHeight(1, 24.0);

    for (int i = 0; i < m_rows.size(); ++i) {
        const Entry &entry = m_rows.at(i);
        const int row = i + 2;
        // 文本列显式按字符串写入，避免纯数字学号/课程号丢失前导零，
        // 也避免以 = 开头的文本被误当作公式。
        ok = sheet->writeString(row, 1, entry.studentId, textFormat) && ok;
        ok = sheet->writeString(row, 2, entry.studentName, textFormat) && ok;
        ok = sheet->writeString(row, 3, entry.courseId, textFormat) && ok;
        ok = sheet->writeString(row, 4, entry.courseName, textFormat) && ok;
        ok = sheet->writeNumeric(row, 5, entry.usual, scoreFormat) && ok;
        ok = sheet->writeNumeric(row, 6, entry.lab, scoreFormat) && ok;
        ok = sheet->writeNumeric(row, 7, entry.midterm, scoreFormat) && ok;
        ok = sheet->writeNumeric(row, 8, entry.finalExam, scoreFormat) && ok;
        ok = sheet->writeNumeric(row, 9, entry.total, scoreFormat) && ok;
    }

    const QList<double> widths{12.0, 12.0, 12.0, 24.0, 9.0, 9.0, 9.0, 9.0, 10.0};
    for (int column = 0; column < widths.size(); ++column) {
        document.setColumnWidth(column + 1, widths.at(column));
    }

    if (!ok || !document.saveAs(filePath)) {
        QMessageBox::warning(
            this,
            QStringLiteral("导出失败"),
            QStringLiteral("无法写入 Excel 文件：\n%1\n"
                           "请检查保存位置是否可写，或文件是否正被 Excel/WPS 打开。")
                .arg(QDir::toNativeSeparators(filePath)));
        return;
    }

    // 冻结首行与表头筛选是增强项；即使补写失败，QXlsx 生成的
    // 工作簿仍保持可用，不影响导出成功。
    addFrozenHeaderAndAutoFilter(filePath, m_rows.size() + 1);

    QMessageBox::information(
        this,
        QStringLiteral("导出成功"),
        QStringLiteral("已导出 %1 条记录：\n%2")
            .arg(m_rows.size())
            .arg(QDir::toNativeSeparators(filePath)));
}
