#ifndef COURSEPAGE_H
#define COURSEPAGE_H

#include <QSet>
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

class CoursePage : public QWidget
{
    Q_OBJECT

public:
    explicit CoursePage(DataStore *store,
                        const UserSession &session,
                        QWidget *parent = nullptr);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void addCourse();
    void editSelectedCourse();
    void deleteSelectedCourses();
    void clearSearch();
    void updateCheckStatesFromSelection();
    void onItemChanged(QTableWidgetItem *item);

private:
    void fitColumnsToContents();
    QStringList selectedCourseIds() const;
    QSet<int> selectedRowNumbers() const;
    void applySelectedRows(const QSet<int> &rows);
    void restoreSelectionByIds(const QStringList &ids);
    void handleCheckColumnClick(int row, Qt::KeyboardModifiers modifiers);
    void updateCountLabel();

    DataStore *m_store = nullptr;
    const UserSession *m_session = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QPushButton *m_clearSearchButton = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_countLabel = nullptr;
    bool m_updatingChecks = false;
    bool m_populating = false;
    bool m_userAdjustedColumns = false;
    bool m_adjustingColumns = false;
    int m_anchorRow = -1;
    int m_toggleSelectionRow = -1;
};

#endif // COURSEPAGE_H
