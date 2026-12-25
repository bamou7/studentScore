#ifndef STUDENTPAGE_H
#define STUDENTPAGE_H

#include <QString>
#include <QStringList>
#include <QWidget>

class DataStore;
struct UserSession;
class QEvent;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QTableWidget;
class QTableWidgetItem;

class StudentPage : public QWidget
{
    Q_OBJECT

public:
    explicit StudentPage(DataStore *store,
                         const UserSession &session,
                         QWidget *parent = nullptr);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    virtual QString chooseImportFile();

private:
    void fitColumnsToContents();
    void applyFilter();
    void updateCountLabel();
    void setMultiSelectMode(bool enabled);
    void onSelectionChanged();
    void onItemChanged(QTableWidgetItem *item);
    void addStudent();
    void editSelectedStudent();
    void deleteSelectedStudent();
    void importStudents();

    QString selectedStudentId() const;
    QStringList selectedStudentIds() const;
    void selectStudent(const QString &id);
    void selectStudents(const QStringList &ids);
    int visibleRowCount() const;

    DataStore *m_store = nullptr;
    const UserSession *m_session = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_countLabel = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_clearSearchButton = nullptr;
    QPushButton *m_multiSelectButton = nullptr;
    QPushButton *m_importButton = nullptr;
    bool m_multiSelectMode = false;
    bool m_updatingChecks = false;
    bool m_userAdjustedColumns = false;
    bool m_adjustingColumns = false;
    int m_toggleSelectionRow = -1;
};

#endif // STUDENTPAGE_H
