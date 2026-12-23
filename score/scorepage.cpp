#include "scorepage.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFont>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

namespace {

constexpr double kMinScore = 0.0;
constexpr double kMaxScore = 100.0;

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

    m_saveButton = new QPushButton(QStringLiteral("保存成绩"), entryGroup);
    m_saveButton->setObjectName(QStringLiteral("scoreSaveButton"));
    m_deleteButton = new QPushButton(QStringLiteral("删除成绩"), entryGroup);
    m_deleteButton->setObjectName(QStringLiteral("scoreDeleteButton"));

    auto *actionLayout = new QHBoxLayout();
    actionLayout->setSpacing(6);
    actionLayout->addWidget(m_hintLabel, 1);
    actionLayout->addWidget(m_saveButton);
    actionLayout->addWidget(m_deleteButton);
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
    connect(m_saveButton, &QPushButton::clicked,
            this, &ScorePage::saveScore);
    connect(m_deleteButton, &QPushButton::clicked,
            this, &ScorePage::deleteScore);
    m_table->viewport()->installEventFilter(this);

    if (!canEditScores()) {
        entryGroup->setTitle(QStringLiteral("成绩查看（只读）"));
        m_saveButton->hide();
        m_deleteButton->hide();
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

    m_tableSummaryLabel->setText(
        row == 0
            ? QStringLiteral("暂无成绩记录")
            : QStringLiteral("共 %1 条成绩记录").arg(row));

    // 默认按内容适配各列，最后一列仍自动拉伸；用户拖动过列宽后不覆盖。
    if (!m_userAdjustedColumns) {
        fitColumnsToContents();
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

    const bool hasRecord = ready
        && m_store->findScore(currentStudentId(), currentCourseId()) != nullptr;
    m_deleteButton->setEnabled(editable && hasRecord);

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

    const QString studentId = currentStudentId();
    const QString courseId = currentCourseId();
    if (studentId.isEmpty() || courseId.isEmpty()) {
        QMessageBox::warning(
            this, QStringLiteral("无法删除"),
            QStringLiteral("请先选择学生和课程。"));
        return;
    }

    if (!m_store->findScore(studentId, courseId)) {
        QMessageBox::warning(
            this, QStringLiteral("无法删除"),
            QStringLiteral("当前学生和课程没有成绩记录。"));
        return;
    }

    const Student *student = m_store->findStudent(studentId);
    const Course *course = m_store->findCourse(courseId);
    const QString studentLabel = labelForStudent(student, studentId);
    const QString courseLabel = labelForCourse(course, courseId);

    const QMessageBox::StandardButton answer = QMessageBox::question(
        this, QStringLiteral("确认删除"),
        QStringLiteral("确定要删除 %1 在课程 %2 的成绩记录吗？")
            .arg(studentLabel, courseLabel),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QString error;
    if (!m_store->removeScore(studentId, courseId, &error)) {
        QMessageBox::warning(
            this, QStringLiteral("删除失败"),
            QStringLiteral("成绩删除失败：\n%1").arg(error));
        return;
    }

    // removeScore 成功会发出 changed()，这里再显式刷新一次。
    refresh();

    m_feedbackLabel->setText(
        QStringLiteral("已删除 %1 / %2 的成绩。")
            .arg(studentLabel, courseLabel));
}
