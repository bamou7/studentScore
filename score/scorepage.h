#ifndef SCOREPAGE_H
#define SCOREPAGE_H

#include <QString>
#include <QWidget>

class DataStore;
struct UserSession;
class QEvent;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QShowEvent;
class QTableWidget;

class ScorePage : public QWidget
{
    Q_OBJECT

public:
    explicit ScorePage(DataStore *store,
                       const UserSession &session,
                       QWidget *parent = nullptr);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    virtual QString chooseImportFile();

private slots:
    void handleSelectionChanged();
    void handleValueChanged();
    void newScore();
    void editSelectedScore();
    void setMultiSelectMode(bool enabled);
    void saveScore();
    void deleteScore();
    void importScores();

private:
    void fitColumnsToContents();
    void populateSelectors();
    void loadSelectedScore();
    void updateTotalPreview();
    void updateTable();
    void updateTableSummary();
    void updateControlsState();
    QString currentStudentId() const;
    QString currentCourseId() const;
    bool canEditScores() const;

    DataStore *m_store = nullptr;
    const UserSession *m_session = nullptr;

    QComboBox *m_studentCombo = nullptr;
    QComboBox *m_courseCombo = nullptr;
    QDoubleSpinBox *m_usualSpin = nullptr;
    QDoubleSpinBox *m_labSpin = nullptr;
    QDoubleSpinBox *m_midtermSpin = nullptr;
    QDoubleSpinBox *m_finalSpin = nullptr;
    QLabel *m_totalLabel = nullptr;
    QLabel *m_weightLabel = nullptr;
    QLabel *m_hintLabel = nullptr;
    QLabel *m_feedbackLabel = nullptr;
    QLabel *m_tableSummaryLabel = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_multiSelectButton = nullptr;
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QPushButton *m_importButton = nullptr;
    QTableWidget *m_table = nullptr;
    bool m_multiSelectMode = false;
    bool m_userAdjustedColumns = false;
    bool m_adjustingColumns = false;
    int m_toggleSelectionRow = -1;
};

#endif // SCOREPAGE_H
