#ifndef SCOREPAGE_H
#define SCOREPAGE_H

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

private slots:
    void handleSelectionChanged();
    void handleValueChanged();
    void saveScore();
    void deleteScore();

private:
    void fitColumnsToContents();
    void populateSelectors();
    void loadSelectedScore();
    void updateTotalPreview();
    void updateTable();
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
    QPushButton *m_saveButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QTableWidget *m_table = nullptr;
    bool m_userAdjustedColumns = false;
    bool m_adjustingColumns = false;
    int m_toggleSelectionRow = -1;
};

#endif // SCOREPAGE_H
