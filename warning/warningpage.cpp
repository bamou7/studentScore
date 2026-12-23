#include "warningpage.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QShowEvent>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>
#include <vector>

namespace {

QTableWidgetItem *makeItem(const QString &text, Qt::Alignment alignment)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(alignment);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}

bool sameRule(const WarningRule &left, const WarningRule &right)
{
    return left.passLine == right.passLine
        && left.averageLine == right.averageLine
        && left.failCountLine == right.failCountLine;
}

void styleLevelItem(QTableWidgetItem *item, WarningLevel level)
{
    QFont font = item->font();
    font.setBold(true);
    item->setFont(font);
    if (level == WarningLevel::Red) {
        item->setForeground(QBrush(QColor(QStringLiteral("#b42318"))));
        item->setBackground(QBrush(QColor(QStringLiteral("#fdecea"))));
    } else if (level == WarningLevel::Yellow) {
        item->setForeground(QBrush(QColor(QStringLiteral("#92400e"))));
        item->setBackground(QBrush(QColor(QStringLiteral("#fff4d6"))));
    } else {
        item->setForeground(QBrush(QColor(QStringLiteral("#166534"))));
        item->setBackground(QBrush(QColor(QStringLiteral("#ecfdf3"))));
    }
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

} // namespace

WarningPage::WarningPage(DataStore *store,
                         const UserSession &session,
                         QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_session(&session)
{
    setObjectName(QStringLiteral("warningPage"));
    buildUi();

    if (!Permissions::canEditWarningRules(session)) {
        // 老师、学生只读查看预警规则，不显示保存规则入口。
        m_ruleGroup->setEnabled(false);
        m_ruleGroup->setToolTip(QStringLiteral("当前身份只能查看预警规则，只有辅导员可以修改。"));
        m_applyButton->hide();
    }
    if (Permissions::isOwnDataOnly(session)) {
        m_ruleGroup->hide();
        if (m_captionLabel) {
            m_captionLabel->setText(QStringLiteral("我的预警信息（本人）"));
        }
    }

    if (m_store) {
        connect(m_store, &DataStore::changed, this, &WarningPage::refresh);
    }
    refresh();
}

void WarningPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    QTimer::singleShot(0, this, [this]() {
        if (!m_userAdjustedColumns) {
            fitColumnsToContents();
        }
    });
}

void WarningPage::fitColumnsToContents()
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

bool WarningPage::eventFilter(QObject *watched, QEvent *event)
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

void WarningPage::buildUi()
{
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(8);

    auto *title = new QLabel(QStringLiteral("学业预警"), this);
    title->setStyleSheet(QStringLiteral("font-size: 16pt; font-weight: bold;"));
    rootLayout->addWidget(title);

    m_ruleGroup = qobject_cast<QGroupBox *>(createRuleGroup());
    if (!m_store) {
        m_ruleGroup->setEnabled(false);
    }
    rootLayout->addWidget(m_ruleGroup);

    auto *ruleNote = new QLabel(
        QStringLiteral("说明：当前使用可配置的简化预警规则（v1），阈值可参考学校规则和教师要求调整；"
                       "该规则并非学校官方规则，正式规则确认后以学校文件为准。"),
        this);
    ruleNote->setObjectName(QStringLiteral("warningRuleNoteLabel"));
    ruleNote->setWordWrap(true);
    ruleNote->setStyleSheet(QStringLiteral("color: #666666;"));
    rootLayout->addWidget(ruleNote);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName(QStringLiteral("warningSummaryLabel"));
    m_summaryLabel->setWordWrap(true);
    rootLayout->addWidget(m_summaryLabel);

    m_contentStack = new QStackedWidget(this);
    m_contentStack->setObjectName(QStringLiteral("warningContentStack"));
    m_contentStack->addWidget(createTablePage());
    m_contentStack->addWidget(createEmptyPage());
    rootLayout->addWidget(m_contentStack, 1);
}

QWidget *WarningPage::createRuleGroup()
{
    auto *group = new QGroupBox(QStringLiteral("预警规则"), this);
    group->setObjectName(QStringLiteral("warningRuleGroup"));

    auto *layout = new QGridLayout(group);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setHorizontalSpacing(8);
    layout->setVerticalSpacing(6);

    auto makeScoreSpin = [group](const QString &objectName) {
        auto *spin = new QDoubleSpinBox(group);
        spin->setObjectName(objectName);
        spin->setRange(0.0, 100.0);
        spin->setDecimals(2);
        spin->setSingleStep(1.0);
        spin->setSuffix(QStringLiteral(" 分"));
        spin->setMinimumWidth(110);
        spin->setKeyboardTracking(false);
        return spin;
    };

    m_passLineSpin = makeScoreSpin(QStringLiteral("passLineSpin"));
    m_passLineSpin->setValue(60.0);
    m_passLineSpin->setToolTip(QStringLiteral("课程总评低于该值视为不及格"));

    m_averageLineSpin = makeScoreSpin(QStringLiteral("averageLineSpin"));
    m_averageLineSpin->setValue(60.0);
    m_averageLineSpin->setToolTip(QStringLiteral("学分加权平均分低于该值触发平均分预警"));

    m_failCountLineSpin = new QSpinBox(group);
    m_failCountLineSpin->setObjectName(QStringLiteral("failCountLineSpin"));
    m_failCountLineSpin->setRange(1, std::numeric_limits<int>::max());
    m_failCountLineSpin->setValue(2);
    m_failCountLineSpin->setSuffix(QStringLiteral(" 门"));
    m_failCountLineSpin->setMinimumWidth(110);
    m_failCountLineSpin->setKeyboardTracking(false);
    m_failCountLineSpin->setToolTip(QStringLiteral("不及格门数达到该值触发红色预警"));

    layout->addWidget(new QLabel(QStringLiteral("单科及格线："), group), 0, 0);
    layout->addWidget(m_passLineSpin, 0, 1);
    layout->addWidget(new QLabel(QStringLiteral("平均分预警线："), group), 0, 2);
    layout->addWidget(m_averageLineSpin, 0, 3);
    layout->addWidget(new QLabel(QStringLiteral("不及格门数预警线："), group), 0, 4);
    layout->addWidget(m_failCountLineSpin, 0, 5);
    layout->setColumnStretch(6, 1);

    auto *refreshButton = new QPushButton(QStringLiteral("重新计算"), group);
    refreshButton->setObjectName(QStringLiteral("refreshButton"));
    refreshButton->setToolTip(QStringLiteral("按当前规则重新计算预警名单"));

    m_applyButton = new QPushButton(QStringLiteral("应用规则"), group);
    m_applyButton->setObjectName(QStringLiteral("applyRuleButton"));
    m_applyButton->setToolTip(QStringLiteral("保存预警规则并立即重新计算"));
    QPushButton *applyButton = m_applyButton;

    auto *buttonLayout = new QHBoxLayout;
    buttonLayout->setContentsMargins(0, 0, 0, 0);
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(refreshButton);
    buttonLayout->addWidget(applyButton);
    layout->addLayout(buttonLayout, 1, 0, 1, 7);

    const auto markDirty = [this]() {
        if (!m_syncingInputs) {
            m_ruleDirty = true;
        }
    };
    connect(m_passLineSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [markDirty](double) { markDirty(); });
    connect(m_averageLineSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [markDirty](double) { markDirty(); });
    connect(m_failCountLineSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, [markDirty](int) { markDirty(); });
    connect(refreshButton, &QPushButton::clicked, this, &WarningPage::refresh);
    connect(applyButton, &QPushButton::clicked, this, &WarningPage::applyRule);

    return group;
}

QWidget *WarningPage::createTablePage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_captionLabel = new QLabel(
        QStringLiteral("预警名单（仅显示黄色 / 红色预警）"), page);
    layout->addWidget(m_captionLabel);

    m_table = new QTableWidget(page);
    m_table->setObjectName(QStringLiteral("warningTable"));
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels(QStringList{
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("学分加权平均分"),
        QStringLiteral("不及格门数"),
        QStringLiteral("等级"),
        QStringLiteral("原因")});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setMinimumHeight(240);
    m_table->setSortingEnabled(false);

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
    connect(header, &QHeaderView::sectionResized, this,
            [this](int, int, int) { m_table->resizeRowsToContents(); });
    m_table->viewport()->installEventFilter(this);

    layout->addWidget(m_table, 1);
    return page;
}

QWidget *WarningPage::createEmptyPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);

    m_emptyLabel = new QLabel(page);
    m_emptyLabel->setObjectName(QStringLiteral("warningEmptyLabel"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_emptyLabel->setStyleSheet(QStringLiteral("color: #666666; padding: 24px;"));
    layout->addWidget(m_emptyLabel, 1);
    return page;
}

void WarningPage::refresh()
{
    if (!m_summaryLabel || !m_table || !m_contentStack || !m_emptyLabel) {
        return;
    }

    if (!m_store) {
        m_table->setRowCount(0);
        m_summaryLabel->setText(
            QStringLiteral("数据服务不可用，无法读取预警规则。"));
        m_emptyLabel->setText(
            QStringLiteral("数据服务不可用，无法加载学业预警。"));
        m_contentStack->setCurrentIndex(1);
        return;
    }

    const WarningRule rule = m_store->warningRule();
    if (!sameRule(rule, m_syncedRule) || !m_ruleDirty) {
        syncRuleInputs(rule);
        m_syncedRule = rule;
        m_ruleDirty = false;
    }

    std::vector<WarningRecord> records = evaluateWarnings(*m_store);
    const bool ownOnly = m_session
        && Permissions::isOwnDataOnly(*m_session);
    if (ownOnly) {
        auto it = std::find_if(records.cbegin(), records.cend(),
                               [this](const WarningRecord &record) {
                                   return record.studentId == m_session->userId;
                               });
        std::vector<WarningRecord> ownRecords;
        if (it != records.cend()) {
            ownRecords.push_back(*it);
        }
        records = std::move(ownRecords);
    }

    int redCount = 0;
    int yellowCount = 0;
    int normalCount = 0;
    int noScoreCount = 0;
    std::vector<WarningRecord> warnings;
    warnings.reserve(records.size());

    for (const WarningRecord &record : records) {
        if (record.average < 0.0) {
            ++noScoreCount;
        }
        switch (record.level) {
        case WarningLevel::Red:
            ++redCount;
            warnings.push_back(record);
            break;
        case WarningLevel::Yellow:
            ++yellowCount;
            warnings.push_back(record);
            break;
        case WarningLevel::None:
            ++normalCount;
            break;
        }
    }

    std::sort(warnings.begin(), warnings.end(),
              [](const WarningRecord &left, const WarningRecord &right) {
                  if (left.level != right.level) {
                      return static_cast<int>(left.level)
                          > static_cast<int>(right.level);
                  }
                  const double leftAverage = left.average < 0.0
                      ? std::numeric_limits<double>::infinity()
                      : left.average;
                  const double rightAverage = right.average < 0.0
                      ? std::numeric_limits<double>::infinity()
                      : right.average;
                  if (leftAverage != rightAverage) {
                      return leftAverage < rightAverage;
                  }
                  return left.studentId < right.studentId;
              });

    // 老师/辅导员只看黄色和红色预警；学生本人即使正常也显示自己的状态行。
    std::vector<WarningRecord> displayRows = warnings;
    if (ownOnly) {
        displayRows.clear();
        if (!records.empty()) {
            displayRows.push_back(records.front());
        }
    }

    m_table->setUpdatesEnabled(false);
    m_table->setRowCount(static_cast<int>(displayRows.size()));
    const Qt::Alignment leftAlign = Qt::AlignVCenter | Qt::AlignLeft;
    const Qt::Alignment centerAlign = Qt::AlignCenter;
    const Qt::Alignment rightAlign = Qt::AlignVCenter | Qt::AlignRight;
    for (int row = 0; row < static_cast<int>(displayRows.size()); ++row) {
        const WarningRecord &entry = displayRows.at(static_cast<size_t>(row));
        m_table->setItem(row, 0, makeItem(entry.studentId, leftAlign));
        m_table->setItem(row, 1, makeItem(entry.studentName, leftAlign));
        const QString averageText = entry.average < 0.0
            ? QStringLiteral("—")
            : formatWarningNumber(entry.average);
        m_table->setItem(row, 2, makeItem(averageText, rightAlign));
        m_table->setItem(row, 3,
                         makeItem(QString::number(entry.failedCount), centerAlign));
        QTableWidgetItem *levelItem = makeItem(warningLevelText(entry.level),
                                               centerAlign);
        styleLevelItem(levelItem, entry.level);
        m_table->setItem(row, 4, levelItem);
        QString reasonText = entry.reason;
        if (reasonText.isEmpty() && entry.level == WarningLevel::None) {
            reasonText = entry.average < 0.0
                ? QStringLiteral("暂无成绩，不参与预警")
                : QStringLiteral("未达到预警条件");
        }
        QTableWidgetItem *reasonItem = makeItem(reasonText, leftAlign);
        reasonItem->setToolTip(reasonText);
        m_table->setItem(row, 5, reasonItem);
    }
    m_table->setUpdatesEnabled(true);
    m_table->resizeRowsToContents();

    // 默认按内容适配前几列，原因列保持自动拉伸换行；用户拖动过列宽后保持手动值。
    if (!m_userAdjustedColumns) {
        fitColumnsToContents();
    }

    if (ownOnly) {
        m_emptyLabel->setText(
            QStringLiteral("未找到当前学生信息，无法计算预警。"));
    } else {
        m_emptyLabel->setText(emptyStateText(static_cast<int>(records.size()),
                                             noScoreCount));
    }
    m_contentStack->setCurrentIndex(displayRows.empty() ? 1 : 0);
    updateSummary(static_cast<int>(records.size()), redCount, yellowCount,
                  normalCount, noScoreCount,
                  ownOnly && !records.empty() ? &records.front() : nullptr);
}

void WarningPage::applyRule()
{
    if (!m_session || !Permissions::canEditWarningRules(*m_session)) {
        return;
    }
    if (!m_store) {
        QMessageBox::warning(this, QStringLiteral("规则设置失败"),
                             QStringLiteral("数据服务不可用，无法保存预警规则。"));
        return;
    }

    const WarningRule rule = ruleFromInputs();
    QString error;
    if (!m_store->setWarningRule(rule, &error)) {
        QMessageBox::warning(
            this,
            QStringLiteral("规则设置失败"),
            QStringLiteral("保存预警规则失败：\n%1")
                .arg(error.isEmpty() ? QStringLiteral("未知错误") : error));
        return;
    }

    m_syncedRule = m_store->warningRule();
    m_ruleDirty = false;
}

void WarningPage::syncRuleInputs(const WarningRule &rule)
{
    if (!m_passLineSpin || !m_averageLineSpin || !m_failCountLineSpin) {
        return;
    }

    m_syncingInputs = true;
    m_passLineSpin->setValue(rule.passLine);
    m_averageLineSpin->setValue(rule.averageLine);
    m_failCountLineSpin->setValue(rule.failCountLine);
    m_syncingInputs = false;
}

WarningRule WarningPage::ruleFromInputs() const
{
    WarningRule rule;
    if (m_passLineSpin) {
        rule.passLine = m_passLineSpin->value();
    }
    if (m_averageLineSpin) {
        rule.averageLine = m_averageLineSpin->value();
    }
    if (m_failCountLineSpin) {
        rule.failCountLine = m_failCountLineSpin->value();
    }
    return rule;
}

void WarningPage::updateSummary(int total, int redCount, int yellowCount,
                                int normalCount, int noScoreCount,
                                const WarningRecord *ownRecord)
{
    const WarningRule rule = m_store ? m_store->warningRule() : WarningRule{};
    const QString ruleText = QStringLiteral(
        "当前规则：单科及格线 %1，平均分预警线 %2，不及格门数预警线 %3 门。")
        .arg(formatWarningNumber(rule.passLine))
        .arg(formatWarningNumber(rule.averageLine))
        .arg(rule.failCountLine);

    if (m_session && Permissions::isOwnDataOnly(*m_session)) {
        if (!ownRecord) {
            m_summaryLabel->setText(
                ruleText + QStringLiteral("未找到当前学生的预警信息。"));
            return;
        }
        const QString averageText = ownRecord->average < 0.0
            ? QStringLiteral("暂无成绩")
            : formatWarningNumber(ownRecord->average);
        m_summaryLabel->setText(
            ruleText
            + QStringLiteral("本人预警等级：%1；学分加权平均分：%2；不及格 %3 门。")
                  .arg(warningLevelText(ownRecord->level),
                       averageText,
                       QString::number(ownRecord->failedCount)));
        return;
    }

    QString text = ruleText + QStringLiteral(
        "共 %1 名学生：红色预警 %2 人，黄色预警 %3 人，正常 %4 人")
        .arg(total)
        .arg(redCount)
        .arg(yellowCount)
        .arg(normalCount);
    if (noScoreCount > 0) {
        text += QStringLiteral("（正常人数中有 %1 人暂无成绩，不参与平均分预警）")
                    .arg(noScoreCount);
    }
    m_summaryLabel->setText(text);
}

QString WarningPage::emptyStateText(int total, int noScoreCount)
{
    if (total <= 0) {
        return QStringLiteral("暂无学生数据。请先在“学生管理”中添加学生，再录入成绩。");
    }
    if (noScoreCount >= total) {
        return QStringLiteral("暂无成绩数据：%1 名学生均无成绩，无法计算学业预警。")
            .arg(total);
    }
    if (noScoreCount > 0) {
        return QStringLiteral(
            "暂无预警：已评估 %1 名有成绩的学生，均未达到预警条件；另有 %2 名学生暂无成绩。")
            .arg(total - noScoreCount)
            .arg(noScoreCount);
    }
    return QStringLiteral("暂无预警：当前 %1 名学生均未达到预警条件。").arg(total);
}
