#include "roleselectdialog.h"

#include "datastore.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

RoleSelectDialog::RoleSelectDialog(const DataStore *store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
{
    setObjectName(QStringLiteral("roleSelectDialog"));
    setWindowTitle(QStringLiteral("选择身份"));
    setModal(true);
    setMinimumWidth(460);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto *title = new QLabel(QStringLiteral("请选择进入系统的身份"), this);
    title->setStyleSheet(QStringLiteral("font-size: 14pt; font-weight: bold;"));
    layout->addWidget(title);

    m_studentRadio = new QRadioButton(QStringLiteral("学生"), this);
    m_studentRadio->setObjectName(QStringLiteral("studentRoleRadio"));
    m_teacherRadio = new QRadioButton(QStringLiteral("老师"), this);
    m_teacherRadio->setObjectName(QStringLiteral("teacherRoleRadio"));
    m_counselorRadio = new QRadioButton(QStringLiteral("辅导员"), this);
    m_counselorRadio->setObjectName(QStringLiteral("counselorRoleRadio"));
    m_adminRadio = new QRadioButton(QStringLiteral("管理员"), this);
    m_adminRadio->setObjectName(QStringLiteral("adminRoleRadio"));

    layout->addWidget(m_studentRadio);

    auto *studentRow = new QHBoxLayout;
    studentRow->setContentsMargins(28, 0, 0, 0);
    auto *studentLabel = new QLabel(QStringLiteral("选择学生："), this);
    m_studentCombo = new QComboBox(this);
    m_studentCombo->setObjectName(QStringLiteral("roleStudentCombo"));
    m_studentCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_studentCombo->setMinimumContentsLength(22);
    m_studentCombo->setPlaceholderText(QStringLiteral("请选择学生"));
    m_studentCombo->setCurrentIndex(-1);
    studentRow->addWidget(studentLabel);
    studentRow->addWidget(m_studentCombo, 1);
    layout->addLayout(studentRow);

    if (m_store) {
        for (const Student &student : m_store->students()) {
            m_studentCombo->addItem(
                QStringLiteral("%1  %2（%3）")
                    .arg(student.id, student.name, student.className),
                student.id);
        }
    }
    if (m_studentCombo->count() == 0) {
        m_studentRadio->setEnabled(false);
        m_studentRadio->setToolTip(QStringLiteral("当前没有可选择的学籍学生，请先由老师或辅导员录入学生。"));
    }

    layout->addWidget(m_teacherRadio);
    layout->addWidget(m_counselorRadio);
    layout->addWidget(m_adminRadio);

    m_roleHintLabel = new QLabel(this);
    m_roleHintLabel->setObjectName(QStringLiteral("roleHintLabel"));
    m_roleHintLabel->setWordWrap(true);
    m_roleHintLabel->setStyleSheet(QStringLiteral("color: #555555;"));
    layout->addWidget(m_roleHintLabel);

    auto *demoNote = new QLabel(
        QStringLiteral("当前为演示模式：不校验密码，只切换角色视角；以后由登录账号确定身份和数据范围。"),
        this);
    demoNote->setObjectName(QStringLiteral("roleDemoNoteLabel"));
    demoNote->setWordWrap(true);
    demoNote->setStyleSheet(QStringLiteral("color: #777777;"));
    layout->addWidget(demoNote);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_buttonBox->setObjectName(QStringLiteral("roleButtonBox"));
    if (QPushButton *okButton = m_buttonBox->button(QDialogButtonBox::Ok)) {
        okButton->setObjectName(QStringLiteral("roleConfirmButton"));
        okButton->setText(QStringLiteral("进入系统"));
        okButton->setDefault(true);
    }
    if (QPushButton *cancelButton = m_buttonBox->button(QDialogButtonBox::Cancel)) {
        cancelButton->setObjectName(QStringLiteral("roleCancelButton"));
        cancelButton->setText(QStringLiteral("取消"));
    }
    layout->addWidget(m_buttonBox);

    connect(m_buttonBox, &QDialogButtonBox::accepted,
            this, &RoleSelectDialog::accept);
    connect(m_buttonBox, &QDialogButtonBox::rejected,
            this, &QDialog::reject);
    connect(m_studentRadio, &QRadioButton::toggled,
            this, [this](bool) { updateSelectionState(); });
    connect(m_teacherRadio, &QRadioButton::toggled,
            this, [this](bool) { updateSelectionState(); });
    connect(m_counselorRadio, &QRadioButton::toggled,
            this, [this](bool) { updateSelectionState(); });
    connect(m_adminRadio, &QRadioButton::toggled,
            this, [this](bool) { updateSelectionState(); });
    connect(m_studentCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updateSelectionState(); });

    if (m_studentRadio->isEnabled()) {
        m_studentRadio->setChecked(true);
    } else {
        m_teacherRadio->setChecked(true);
    }
    updateSelectionState();
}

void RoleSelectDialog::setCurrentSession(const UserSession &session)
{
    if (session.role == UserRole::Student && m_studentRadio->isEnabled()) {
        m_studentRadio->setChecked(true);
        const int index = m_studentCombo->findData(session.userId);
        if (index >= 0) {
            m_studentCombo->setCurrentIndex(index);
        }
    } else if (session.role == UserRole::Teacher) {
        m_teacherRadio->setChecked(true);
    } else if (session.role == UserRole::Counselor) {
        m_counselorRadio->setChecked(true);
    } else if (session.role == UserRole::Admin) {
        m_adminRadio->setChecked(true);
    }
    updateSelectionState();
}

UserSession RoleSelectDialog::session() const
{
    return m_session;
}

void RoleSelectDialog::accept()
{
    const UserRole role = selectedRole();
    if (role == UserRole::Student) {
        const QString studentId = selectedStudentId();
        const Student *student = m_store ? m_store->findStudent(studentId)
                                         : nullptr;
        if (!student) {
            return;
        }
        m_session.role = UserRole::Student;
        m_session.userId = student->id;
        m_session.displayName = student->name;
    } else if (role == UserRole::Teacher) {
        m_session.role = UserRole::Teacher;
        m_session.userId.clear();
        m_session.displayName = QStringLiteral("老师");
    } else if (role == UserRole::Counselor) {
        m_session.role = UserRole::Counselor;
        m_session.userId.clear();
        m_session.displayName = QStringLiteral("辅导员");
    } else {
        m_session.role = UserRole::Admin;
        m_session.userId.clear();
        m_session.displayName = QStringLiteral("管理员");
    }
    m_session.authenticated = false;
    QDialog::accept();
}

void RoleSelectDialog::updateSelectionState()
{
    const UserRole role = selectedRole();
    const bool isStudent = role == UserRole::Student;
    const bool hasStudent = isStudent && m_studentCombo->currentIndex() >= 0
        && !selectedStudentId().isEmpty();

    m_studentCombo->setEnabled(isStudent);
    if (QPushButton *okButton = m_buttonBox->button(QDialogButtonBox::Ok)) {
        okButton->setEnabled(!isStudent || hasStudent);
    }

    if (isStudent) {
        m_roleHintLabel->setText(
            QStringLiteral("学生视角：只读查看本人的成绩、平均分、不及格情况和预警信息，看不到其他学生。"));
    } else if (role == UserRole::Teacher) {
        m_roleHintLabel->setText(
            QStringLiteral("老师视角：可管理课程、录入成绩、查询统计和查看预警；学生信息只读，不能修改预警规则。"));
    } else if (role == UserRole::Counselor) {
        m_roleHintLabel->setText(
            QStringLiteral("辅导员视角：可管理学生和课程、查询统计、设置预警规则；成绩只读。"));
    } else {
        m_roleHintLabel->setText(
            QStringLiteral("管理员视角：最高权限，可进入全部页面并完全编辑学生信息、课程、成绩和预警规则。"));
    }
}

UserRole RoleSelectDialog::selectedRole() const
{
    if (m_studentRadio->isChecked()) {
        return UserRole::Student;
    }
    if (m_teacherRadio->isChecked()) {
        return UserRole::Teacher;
    }
    if (m_counselorRadio->isChecked()) {
        return UserRole::Counselor;
    }
    return UserRole::Admin;
}

QString RoleSelectDialog::selectedStudentId() const
{
    return m_studentCombo->currentData().toString();
}
