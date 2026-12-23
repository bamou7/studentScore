#ifndef QUERYPAGE_H
#define QUERYPAGE_H

#include <QString>
#include <QVector>
#include <QWidget>

class DataStore;
struct UserSession;
class QEvent;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QShowEvent;
class QTableWidget;

class QueryPage : public QWidget
{
    Q_OBJECT

public:
    explicit QueryPage(DataStore *store,
                       const UserSession &session,
                       QWidget *parent = nullptr);

public slots:
    void refresh();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Entry
    {
        QString studentId;
        QString studentName;
        QString courseId;
        QString courseName;
        double usual = 0.0;
        double lab = 0.0;
        double midterm = 0.0;
        double finalExam = 0.0;
        double total = 0.0;
        double credit = 0.0;
    };

    QWidget *createFilterBar();
    QWidget *createStatisticsGroup();
    QWidget *createFailGroup();
    QWidget *createDistributionGroup();
    QWidget *createRankingGroup();

    void rebuildFilters();
    void refreshResult();
    void refreshDistribution();
    void refreshRanking();
    void fitColumnsToContents();
    void updateStudentAverage(const QString &studentId);
    void exportExcel();

    DataStore *m_store = nullptr;
    const UserSession *m_session = nullptr;

    QComboBox *m_studentFilter = nullptr;
    QComboBox *m_courseFilter = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QDoubleSpinBox *m_minTotalSpin = nullptr;
    QDoubleSpinBox *m_maxTotalSpin = nullptr;
    QLabel *m_rangeHintLabel = nullptr;
    QPushButton *m_queryButton = nullptr;
    QPushButton *m_exportButton = nullptr;

    QTableWidget *m_table = nullptr;

    QLabel *m_countLabel = nullptr;
    QLabel *m_averageLabel = nullptr;
    QLabel *m_maxLabel = nullptr;
    QLabel *m_minLabel = nullptr;
    QLabel *m_passRateLabel = nullptr;
    QLabel *m_studentAverageLabel = nullptr;
    QLabel *m_emptyHintLabel = nullptr;

    QTableWidget *m_failTable = nullptr;
    QLabel *m_failHintLabel = nullptr;

    QTableWidget *m_distributionTable = nullptr;

    QTableWidget *m_rankTable = nullptr;
    QLabel *m_rankHintLabel = nullptr;

    QVector<Entry> m_rows;
    bool m_userAdjustedScoreColumns = false;
    bool m_adjustingScoreColumns = false;
    bool m_userAdjustedFailColumns = false;
    bool m_adjustingFailColumns = false;
    bool m_userAdjustedDistributionColumns = false;
    bool m_adjustingDistributionColumns = false;
    bool m_userAdjustedRankColumns = false;
    bool m_adjustingRankColumns = false;
    QTableWidget *m_toggleSelectionTable = nullptr;
    int m_toggleSelectionRow = -1;
};

#endif // QUERYPAGE_H
