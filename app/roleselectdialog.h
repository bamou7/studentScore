#ifndef ROLESELECTDIALOG_H
#define ROLESELECTDIALOG_H

#include "user_session.h"

#include <QDialog>

class DataStore;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QRadioButton;

class RoleSelectDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RoleSelectDialog(const DataStore *store, QWidget *parent = nullptr);

    void setCurrentSession(const UserSession &session);
    UserSession session() const;

public slots:
    void accept() override;

private slots:
    void updateSelectionState();

private:
    UserRole selectedRole() const;
    QString selectedStudentId() const;

    const DataStore *m_store = nullptr;

    QRadioButton *m_studentRadio = nullptr;
    QRadioButton *m_teacherRadio = nullptr;
    QRadioButton *m_counselorRadio = nullptr;
    QRadioButton *m_adminRadio = nullptr;
    QComboBox *m_studentCombo = nullptr;
    QLabel *m_roleHintLabel = nullptr;
    QDialogButtonBox *m_buttonBox = nullptr;
    UserSession m_session;
};

#endif // ROLESELECTDIALOG_H
