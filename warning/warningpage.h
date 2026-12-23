#ifndef WARNINGPAGE_H
#define WARNINGPAGE_H

#include "warning_rule.h"
#include "warningcalculator.h"

#include <QWidget>

class DataStore;
struct UserSession;
class QEvent;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QPushButton;
class QShowEvent;
class QSpinBox;
class QStackedWidget;
class QTableWidget;

class WarningPage : public QWidget
{
    Q_OBJECT

public:
    explicit WarningPage(DataStore *store,
                         const UserSession &session,
                         QWidget *parent = nullptr);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private slots:
    void applyRule();

private:
    void buildUi();
    QWidget *createRuleGroup();
    QWidget *createTablePage();
    QWidget *createEmptyPage();
    void fitColumnsToContents();
    void syncRuleInputs(const WarningRule &rule);
    WarningRule ruleFromInputs() const;
    void updateSummary(int total,
                       int redCount,
                       int yellowCount,
                       int normalCount,
                       int noScoreCount,
                       const WarningRecord *ownRecord);
    static QString emptyStateText(int total, int noScoreCount);

    DataStore *m_store = nullptr;
    const UserSession *m_session = nullptr;

    QGroupBox *m_ruleGroup = nullptr;
    QPushButton *m_applyButton = nullptr;
    QLabel *m_captionLabel = nullptr;
    QDoubleSpinBox *m_passLineSpin = nullptr;
    QDoubleSpinBox *m_averageLineSpin = nullptr;
    QSpinBox *m_failCountLineSpin = nullptr;

    QLabel *m_summaryLabel = nullptr;
    QTableWidget *m_table = nullptr;
    QStackedWidget *m_contentStack = nullptr;
    QLabel *m_emptyLabel = nullptr;

    WarningRule m_syncedRule;
    bool m_ruleDirty = false;
    bool m_syncingInputs = false;
    bool m_userAdjustedColumns = false;
    bool m_adjustingColumns = false;
    int m_toggleSelectionRow = -1;
};

#endif // WARNINGPAGE_H
