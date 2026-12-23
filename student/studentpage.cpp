#include "studentpage.h"

#include "datastore.h"
#include "permissions.h"
#include "user_session.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontMetrics>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>

namespace {

constexpr int kSelectColumn = 0;
constexpr int kIdColumn = 1;
constexpr int kNameColumn = 2;
constexpr int kClassColumn = 3;
constexpr int kMajorColumn = 4;
constexpr int kColumnCount = 5;

// 新增/编辑学生共用弹窗。学号是否只读由 idEditable 决定。
class StudentDialog : public QDialog
{
public:
    StudentDialog(const QString &title,
                  const DataStore *store,
                  const Student *initial,
                  bool idEditable,
                  QWidget *parent = nullptr)
        : QDialog(parent)
        , m_store(store)
        , m_idEditable(idEditable)
    {
        setObjectName(QStringLiteral("studentDialog"));
        setWindowTitle(title);
        setModal(true);
        setMinimumWidth(400);

        m_idEdit = new QLineEdit(this);
        m_idEdit->setObjectName(QStringLiteral("studentIdEdit"));
        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setObjectName(QStringLiteral("studentNameEdit"));
        m_classNameEdit = new QLineEdit(this);
        m_classNameEdit->setObjectName(QStringLiteral("studentClassNameEdit"));
        m_majorEdit = new QLineEdit(this);
        m_majorEdit->setObjectName(QStringLiteral("studentMajorEdit"));

        m_idEdit->setPlaceholderText(QStringLiteral("例如：20260004"));
        m_idEdit->setReadOnly(!idEditable);
        if (!idEditable) {
            m_idEdit->setToolTip(QStringLiteral("学号创建后不可修改"));
        }

        if (initial) {
            m_idEdit->setText(initial->id);
            m_nameEdit->setText(initial->name);
            m_classNameEdit->setText(initial->className);
            m_majorEdit->setText(initial->major);
        }

        auto *formLayout = new QFormLayout;
        formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
        formLayout->addRow(QStringLiteral("学号："), m_idEdit);
        formLayout->addRow(QStringLiteral("姓名："), m_nameEdit);
        formLayout->addRow(QStringLiteral("班级："), m_classNameEdit);
        formLayout->addRow(QStringLiteral("专业："), m_majorEdit);

        auto *buttonBox = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttonBox->setObjectName(QStringLiteral("studentDialogButtonBox"));

        if (QPushButton *okButton = buttonBox->button(QDialogButtonBox::Ok)) {
            okButton->setObjectName(QStringLiteral("studentDialogOkButton"));
            okButton->setText(QStringLiteral("确定"));
            okButton->setDefault(true);
        }
        if (QPushButton *cancelButton =
                buttonBox->button(QDialogButtonBox::Cancel)) {
            cancelButton->setObjectName(QStringLiteral("studentDialogCancelButton"));
            cancelButton->setText(QStringLiteral("取消"));
        }

        auto *layout = new QVBoxLayout(this);
        layout->addLayout(formLayout);
        layout->addWidget(buttonBox);

        connect(buttonBox, &QDialogButtonBox::accepted,
                this, &StudentDialog::accept);
        connect(buttonBox, &QDialogButtonBox::rejected,
                this, &QDialog::reject);

        if (idEditable) {
            m_idEdit->setFocus();
        } else {
            m_nameEdit->setFocus();
            m_nameEdit->selectAll();
        }
    }

    // 确定前做必填和重复学号校验，校验不通过时弹窗保持打开。
    void accept() override
    {
        const Student candidate = student();

        QLineEdit *target = nullptr;
        QString message;
        if (candidate.id.isEmpty()) {
            message = QStringLiteral("学号不能为空");
            target = m_idEdit;
        } else if (candidate.name.isEmpty()) {
            message = QStringLiteral("姓名不能为空");
            target = m_nameEdit;
        } else if (candidate.className.isEmpty()) {
            message = QStringLiteral("班级不能为空");
            target = m_classNameEdit;
        } else if (candidate.major.isEmpty()) {
            message = QStringLiteral("专业不能为空");
            target = m_majorEdit;
        }

        if (!message.isEmpty()) {
            QMessageBox::warning(this, QStringLiteral("提示"), message);
            if (target) {
                target->setFocus();
                target->selectAll();
            }
            return;
        }

        if (m_idEditable && m_store && m_store->findStudent(candidate.id)) {
            QMessageBox::warning(
                this,
                QStringLiteral("提示"),
                QStringLiteral("学号已存在：%1").arg(candidate.id));
            m_idEdit->setFocus();
            m_idEdit->selectAll();
            return;
        }

        QDialog::accept();
    }

    Student student() const
    {
        Student value;
        value.id = m_idEdit->text().trimmed();
        value.name = m_nameEdit->text().trimmed();
        value.className = m_classNameEdit->text().trimmed();
        value.major = m_majorEdit->text().trimmed();
        return value;
    }

private:
    const DataStore *m_store = nullptr;
    bool m_idEditable = true;
    QLineEdit *m_idEdit = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_classNameEdit = nullptr;
    QLineEdit *m_majorEdit = nullptr;
};

QStringList rowValues(const Student &student)
{
    return QStringList{student.id, student.name, student.className,
                       student.major};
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

StudentPage::StudentPage(DataStore *store,
                         const UserSession &session,
                         QWidget *parent)
    : QWidget(parent)
    , m_store(store)
    , m_session(&session)
{
    setObjectName(QStringLiteral("studentPage"));

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(8);

    auto *toolLayout = new QHBoxLayout;
    toolLayout->setSpacing(8);

    auto *searchLabel = new QLabel(QStringLiteral("搜索："), this);
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setObjectName(QStringLiteral("studentSearchEdit"));
    m_searchEdit->setPlaceholderText(QStringLiteral("按学号或姓名搜索"));
    m_searchEdit->setClearButtonEnabled(false);

    m_clearSearchButton = new QPushButton(QStringLiteral("清除搜索"), this);
    m_clearSearchButton->setObjectName(QStringLiteral("clearStudentSearchButton"));

    m_addButton = new QPushButton(QStringLiteral("新增学生"), this);
    m_addButton->setObjectName(QStringLiteral("addStudentButton"));

    m_editButton = new QPushButton(QStringLiteral("编辑选中学生"), this);
    m_editButton->setObjectName(QStringLiteral("editStudentButton"));

    m_multiSelectButton = new QPushButton(QStringLiteral("多选"), this);
    m_multiSelectButton->setObjectName(QStringLiteral("multiSelectButton"));
    m_multiSelectButton->setCheckable(true);
    m_multiSelectButton->setToolTip(
        QStringLiteral("开启后显示复选框，可勾选多个学生；支持 Shift/Ctrl 选择多行"));

    m_deleteButton = new QPushButton(QStringLiteral("删除选中学生"), this);
    m_deleteButton->setObjectName(QStringLiteral("deleteStudentButton"));

    toolLayout->addWidget(searchLabel);
    toolLayout->addWidget(m_searchEdit, 1);
    toolLayout->addWidget(m_clearSearchButton);
    toolLayout->addSpacing(16);
    toolLayout->addWidget(m_addButton);
    toolLayout->addWidget(m_editButton);
    toolLayout->addWidget(m_multiSelectButton);
    toolLayout->addWidget(m_deleteButton);
    mainLayout->addLayout(toolLayout);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("studentTable"));
    m_table->setColumnCount(kColumnCount);
    m_table->setHorizontalHeaderLabels({
        QStringLiteral("选择"),
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("班级"),
        QStringLiteral("专业"),
    });
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setSortingEnabled(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(28);
    // 所有列（含最后一列）都允许用户拖动列头分隔线调整宽度；
    // 用户没有手动调整过时，每次刷新都按内容适配列宽，避免默认状态文字被截断；
    // 一旦用户手动拖动过任意列，之后不再自动覆盖用户的列宽。
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->setColumnWidth(kSelectColumn, 56);
    m_table->setColumnHidden(kSelectColumn, true);
    mainLayout->addWidget(m_table, 1);

    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName(QStringLiteral("studentCountLabel"));
    mainLayout->addWidget(m_countLabel);

    connect(m_searchEdit, &QLineEdit::textChanged,
            this, [this](const QString &) { applyFilter(); });
    connect(m_clearSearchButton, &QPushButton::clicked,
            m_searchEdit, &QLineEdit::clear);
    connect(m_addButton, &QPushButton::clicked,
            this, &StudentPage::addStudent);
    connect(m_editButton, &QPushButton::clicked,
            this, &StudentPage::editSelectedStudent);
    connect(m_multiSelectButton, &QPushButton::toggled,
            this, &StudentPage::setMultiSelectMode);
    connect(m_deleteButton, &QPushButton::clicked,
            this, &StudentPage::deleteSelectedStudent);

    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &StudentPage::onSelectionChanged);
    connect(m_table, &QTableWidget::itemChanged,
            this, &StudentPage::onItemChanged);
    m_table->viewport()->installEventFilter(this);

    if (!Permissions::canEditStudents(session)) {
        // 老师视角只读查看学生信息：不显示任何增删改入口。
        m_addButton->hide();
        m_editButton->hide();
        m_multiSelectButton->hide();
        m_deleteButton->hide();
        m_table->setToolTip(QStringLiteral("当前身份只能查看学生信息，不能新增、编辑或删除。"));
    }

    if (m_store) {
        connect(m_store, &DataStore::changed, this, &StudentPage::refresh);
    } else {
        m_addButton->setEnabled(false);
        m_editButton->setEnabled(false);
        m_deleteButton->setEnabled(false);
        m_multiSelectButton->setEnabled(false);
    }

    refresh();

    // 用户拖动列头分隔线时会触发 sectionResized；程序内部自动适配时
    // 用 m_adjustingColumns 屏蔽，避免误判为用户手动调整。
    connect(m_table->horizontalHeader(), &QHeaderView::sectionResized,
            this, [this](int, int, int) {
                // 只有鼠标按住拖动引起的变化才算用户手动调整；窗口显示时的
                // 自动布局也会发 sectionResized，不能把它误判为用户操作。
                if (!m_adjustingColumns
                    && (QApplication::mouseButtons() & Qt::LeftButton)) {
                    m_userAdjustedColumns = true;
                }
            });
}

bool StudentPage::eventFilter(QObject *watched, QEvent *event)
{
    if (m_table && watched == m_table->viewport()) {
        const QEvent::Type type = event->type();
        if (!m_multiSelectMode
            && (type == QEvent::MouseButtonPress
                || type == QEvent::MouseButtonRelease)) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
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
                } else {
                    const bool clearAgain = m_toggleSelectionRow >= 0
                        && mouseEvent->modifiers() == Qt::NoModifier
                        && index.isValid()
                        && index.row() == m_toggleSelectionRow;
                    m_toggleSelectionRow = -1;
                    if (clearAgain) {
                        m_table->clearSelection();
                        return true;
                    }
                }
            }
        } else if (m_multiSelectMode
                   && (type == QEvent::MouseButtonPress
                       || type == QEvent::MouseButtonRelease
                       || type == QEvent::MouseButtonDblClick)) {
            auto *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                const QModelIndex index =
                    m_table->indexAt(mouseEvent->position().toPoint());
                if (index.isValid() && index.column() == kSelectColumn) {
                    // 在复选框列内任意位置点击都切换该行勾选状态，且不影响
                    // 其他已勾选的行；按住 Shift/Ctrl 的行选择由表格自身处理。
                    if (type == QEvent::MouseButtonPress) {
                        QTableWidgetItem *item =
                            m_table->item(index.row(), kSelectColumn);
                        if (item) {
                            item->setCheckState(
                                item->checkState() == Qt::Checked
                                    ? Qt::Unchecked
                                    : Qt::Checked);
                        }
                    }
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void StudentPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // 页面第一次变为可见、字体和布局真正生效后再适配一次；
    // 构造阶段的 sizeHint 可能只有表头宽度，会把单元格文字截成省略号。
    QTimer::singleShot(0, this, [this]() {
        if (!m_userAdjustedColumns) {
            fitColumnsToContents();
        }
    });
}

void StudentPage::fitColumnsToContents()
{
    if (!m_table) {
        return;
    }
    m_adjustingColumns = true;
    m_table->resizeColumnsToContents();
    // 页面隐藏或构造阶段 resizeColumnsToContents 可能只算到表头宽度；
    // 再用字体度量兜底，确保每个单元格文字都有足够宽度。
    for (int column = kIdColumn; column < kColumnCount; ++column) {
        m_table->setColumnWidth(
            column, qMax(m_table->columnWidth(column),
                         measuredColumnWidth(m_table, column)));
    }
    const int selectTextWidth = m_table->horizontalHeader()->fontMetrics()
                                    .horizontalAdvance(QStringLiteral("选择"));
    m_table->setColumnWidth(kSelectColumn, qMax(56, selectTextWidth + 36));
    m_adjustingColumns = false;
}

void StudentPage::refresh()
{
    if (!m_table) {
        return;
    }

    const QStringList selectedIds = selectedStudentIds();

    m_updatingChecks = true;
    m_table->setRowCount(0);

    if (m_store) {
        const std::vector<Student> &students = m_store->students();
        const int rowCount = static_cast<int>(students.size());
        m_table->setRowCount(rowCount);
        for (int row = 0; row < rowCount; ++row) {
            auto *selectItem = new QTableWidgetItem;
            selectItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable
                                 | Qt::ItemIsUserCheckable);
            selectItem->setCheckState(Qt::Unchecked);
            selectItem->setTextAlignment(Qt::AlignCenter);
            m_table->setItem(row, kSelectColumn, selectItem);

            const QStringList values =
                rowValues(students[static_cast<std::size_t>(row)]);
            for (int column = 0; column < values.size(); ++column) {
                auto *item = new QTableWidgetItem(values.at(column));
                item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                m_table->setItem(row, kIdColumn + column, item);
            }
        }
    }
    m_updatingChecks = false;

    applyFilter();
    selectStudents(selectedIds);

    // 用户尚未手动拖动过列宽时，按当前内容自动适配，保证默认状态不截断文字。
    // 手动拖动过任意一列后（m_userAdjustedColumns），后续刷新保留用户列宽。
    if (!m_userAdjustedColumns) {
        fitColumnsToContents();
    }
    updateCountLabel();
}

void StudentPage::applyFilter()
{
    if (!m_table || !m_searchEdit) {
        return;
    }

    const QString keyword = m_searchEdit->text().trimmed();
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *idItem = m_table->item(row, kIdColumn);
        const QTableWidgetItem *nameItem = m_table->item(row, kNameColumn);
        const QString id = idItem ? idItem->text() : QString();
        const QString name = nameItem ? nameItem->text() : QString();
        const bool matches = keyword.isEmpty()
            || id.contains(keyword, Qt::CaseInsensitive)
            || name.contains(keyword, Qt::CaseInsensitive);
        m_table->setRowHidden(row, !matches);
    }

    // 当前选中行被搜索条件隐藏时，只取消这些行的选中，保留可见行的勾选。
    const QModelIndexList selected =
        m_table->selectionModel()->selectedRows(kSelectColumn);
    for (const QModelIndex &index : selected) {
        if (m_table->isRowHidden(index.row())) {
            m_table->selectionModel()->select(
                index,
                QItemSelectionModel::Deselect | QItemSelectionModel::Rows);
        }
    }

    updateCountLabel();
}

void StudentPage::updateCountLabel()
{
    if (!m_countLabel || !m_table) {
        return;
    }

    const int totalCount = m_table->rowCount();
    QString text;
    if (m_searchEdit && !m_searchEdit->text().trimmed().isEmpty()) {
        text = QStringLiteral("显示 %1 / 共 %2 名学生")
                   .arg(visibleRowCount())
                   .arg(totalCount);
    } else {
        text = QStringLiteral("共 %1 名学生").arg(totalCount);
    }

    if (m_multiSelectMode) {
        text += QStringLiteral("　｜　已选 %1 人")
                    .arg(selectedStudentIds().size());
    }
    m_countLabel->setText(text);
}

void StudentPage::setMultiSelectMode(bool enabled)
{
    if (!m_table) {
        return;
    }

    m_multiSelectMode = enabled;
    m_adjustingColumns = true;
    m_table->setColumnHidden(kSelectColumn, !enabled);
    m_adjustingColumns = false;

    if (enabled) {
        m_table->setSelectionMode(QAbstractItemView::ExtendedSelection);
        if (m_editButton) {
            m_editButton->setEnabled(false);
        }
        if (m_deleteButton) {
            m_deleteButton->setText(QStringLiteral("删除所选学生"));
        }
        m_table->setFocus();
    } else {
        m_table->setSelectionMode(QAbstractItemView::SingleSelection);
        const QModelIndexList selected =
            m_table->selectionModel()->selectedRows(kSelectColumn);
        if (!selected.isEmpty()) {
            m_table->selectRow(selected.first().row());
        }
        if (m_editButton) {
            m_editButton->setEnabled(m_store != nullptr);
        }
        if (m_deleteButton) {
            m_deleteButton->setText(QStringLiteral("删除选中学生"));
        }
    }

    onSelectionChanged();
    updateCountLabel();
}

void StudentPage::onSelectionChanged()
{
    if (!m_table || !m_table->selectionModel() || m_updatingChecks) {
        return;
    }

    m_updatingChecks = true;
    QSet<int> selectedRows;
    const QModelIndexList selected =
        m_table->selectionModel()->selectedRows(kSelectColumn);
    for (const QModelIndex &index : selected) {
        selectedRows.insert(index.row());
    }

    for (int row = 0; row < m_table->rowCount(); ++row) {
        QTableWidgetItem *item = m_table->item(row, kSelectColumn);
        if (!item) {
            continue;
        }
        const Qt::CheckState state =
            selectedRows.contains(row) ? Qt::Checked : Qt::Unchecked;
        if (item->checkState() != state) {
            item->setCheckState(state);
        }
    }
    m_updatingChecks = false;

    updateCountLabel();
}

void StudentPage::onItemChanged(QTableWidgetItem *item)
{
    if (!item || m_updatingChecks || !m_multiSelectMode) {
        return;
    }
    if (item->column() != kSelectColumn) {
        return;
    }
    if (!m_table || !m_table->selectionModel()) {
        return;
    }

    const QModelIndex index = m_table->model()->index(item->row(), kSelectColumn);
    const QItemSelectionModel::SelectionFlags flags =
        (item->checkState() == Qt::Checked
             ? QItemSelectionModel::Select
             : QItemSelectionModel::Deselect)
        | QItemSelectionModel::Rows;
    m_table->selectionModel()->select(index, flags);
}

void StudentPage::addStudent()
{
    if (!m_store || !m_session
        || !Permissions::canEditStudents(*m_session)) {
        return;
    }

    StudentDialog dialog(QStringLiteral("新增学生"), m_store, nullptr, true, this);
    while (dialog.exec() == QDialog::Accepted) {
        const Student student = dialog.student();
        QString error;
        if (m_store->addStudent(student, &error)) {
            refresh();
            if (!m_multiSelectMode) {
                selectStudent(student.id);
            }
            return;
        }
        QMessageBox::warning(
            this,
            QStringLiteral("新增失败"),
            error.isEmpty() ? QStringLiteral("新增学生失败") : error);
    }
}

void StudentPage::editSelectedStudent()
{
    if (!m_store || !m_session
        || !Permissions::canEditStudents(*m_session)) {
        return;
    }

    const QString id = selectedStudentId();
    if (id.isEmpty()) {
        QMessageBox::information(
            this,
            QStringLiteral("提示"),
            QStringLiteral("请先选中要编辑的学生。"));
        return;
    }

    const Student *existing = m_store->findStudent(id);
    if (!existing) {
        QMessageBox::warning(
            this,
            QStringLiteral("提示"),
            QStringLiteral("未找到学号：%1").arg(id));
        refresh();
        return;
    }

    const Student initial = *existing;
    StudentDialog dialog(QStringLiteral("编辑学生"), m_store, &initial, false, this);
    while (dialog.exec() == QDialog::Accepted) {
        Student updated = dialog.student();
        updated.id = initial.id; // 学号创建后不可修改
        QString error;
        if (m_store->updateStudent(updated, &error)) {
            refresh();
            selectStudent(updated.id);
            return;
        }
        QMessageBox::warning(
            this,
            QStringLiteral("编辑失败"),
            error.isEmpty() ? QStringLiteral("更新学生失败") : error);
    }
}

void StudentPage::deleteSelectedStudent()
{
    if (!m_store || !m_session
        || !Permissions::canEditStudents(*m_session)) {
        return;
    }

    const QStringList ids = selectedStudentIds();
    if (ids.isEmpty()) {
        QMessageBox::information(
            this,
            QStringLiteral("提示"),
            QStringLiteral("请先选中要删除的学生。"));
        return;
    }

    QString confirmText;
    if (ids.size() == 1) {
        const Student *student = m_store->findStudent(ids.first());
        const QString name = student ? student->name : QStringLiteral("未知");
        confirmText = QStringLiteral("确定要删除 %1（学号 %2）吗？")
                          .arg(name, ids.first());
    } else {
        confirmText = QStringLiteral("确定要删除选中的 %1 名学生吗？")
                          .arg(ids.size());
    }

    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("确认删除"),
        confirmText,
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) {
        return;
    }

    QStringList failures;
    for (const QString &id : ids) {
        const Student *student = m_store->findStudent(id);
        const QString name = student ? student->name : QStringLiteral("未知");
        QString error;
        if (!m_store->removeStudent(id, &error)) {
            failures.append(
                QStringLiteral("%1（%2）：%3")
                    .arg(name, id,
                         error.isEmpty() ? QStringLiteral("删除失败") : error));
        }
    }

    refresh();
    if (!failures.isEmpty()) {
        QMessageBox::warning(
            this,
            QStringLiteral("删除失败"),
            QStringLiteral("以下学生未能删除：\n%1")
                .arg(failures.join(QLatin1Char('\n'))));
    }
}

QString StudentPage::selectedStudentId() const
{
    const QStringList ids = selectedStudentIds();
    return ids.isEmpty() ? QString() : ids.first();
}

QStringList StudentPage::selectedStudentIds() const
{
    QStringList ids;
    if (!m_table || !m_table->selectionModel()) {
        return ids;
    }

    const QModelIndexList rows =
        m_table->selectionModel()->selectedRows(kSelectColumn);
    for (const QModelIndex &index : rows) {
        const QTableWidgetItem *item = m_table->item(index.row(), kIdColumn);
        if (item && !ids.contains(item->text())) {
            ids.append(item->text());
        }
    }
    return ids;
}

void StudentPage::selectStudent(const QString &id)
{
    if (!m_table || id.isEmpty()) {
        return;
    }

    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *item = m_table->item(row, kIdColumn);
        if (item && item->text() == id) {
            if (!m_table->isRowHidden(row)) {
                m_table->selectRow(row);
            }
            return;
        }
    }
}

void StudentPage::selectStudents(const QStringList &ids)
{
    if (!m_table || !m_table->selectionModel() || ids.isEmpty()) {
        return;
    }

    for (const QString &id : ids) {
        for (int row = 0; row < m_table->rowCount(); ++row) {
            const QTableWidgetItem *item = m_table->item(row, kIdColumn);
            if (item && item->text() == id && !m_table->isRowHidden(row)) {
                const QModelIndex index =
                    m_table->model()->index(row, kSelectColumn);
                m_table->selectionModel()->select(
                    index,
                    QItemSelectionModel::Select | QItemSelectionModel::Rows);
                break;
            }
        }
    }
}

int StudentPage::visibleRowCount() const
{
    if (!m_table) {
        return 0;
    }

    int count = 0;
    for (int row = 0; row < m_table->rowCount(); ++row) {
        if (!m_table->isRowHidden(row)) {
            ++count;
        }
    }
    return count;
}
