#include <QtTest>

#include <xlsxdocument.h>
#include <xlsxworksheet.h>

#include "datastore.h"
#include "permissions.h"
#include "querypage.h"
#include "scorepage.h"
#include "user_session.h"

#include <QAbstractItemView>
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QPushButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <utility>
#include <vector>

namespace {

UserSession makeSession(UserRole role,
                        const QString &userId = QString(),
                        const QString &displayName = QString())
{
    UserSession session;
    session.role = role;
    session.userId = userId;
    session.displayName = displayName;
    return session;
}

UserSession teacherSession()
{
    return makeSession(UserRole::Teacher, QString(), QStringLiteral("老师"));
}

UserSession adminSession()
{
    return makeSession(UserRole::Admin, QString(), QStringLiteral("管理员"));
}

UserSession counselorSession()
{
    return makeSession(UserRole::Counselor, QString(), QStringLiteral("辅导员"));
}

Student makeStudent(const QString &id, const QString &name)
{
    Student student;
    student.id = id;
    student.name = name;
    student.className = QStringLiteral("计科2401");
    student.major = QStringLiteral("计算机科学与技术");
    return student;
}

Course makeCourse(const QString &id, const QString &name,
                  double usual, double lab, double midterm, double finalWeight,
                  double credit = 4.0)
{
    Course course;
    course.id = id;
    course.name = name;
    course.credit = credit;
    course.usualWeight = usual;
    course.labWeight = lab;
    course.midtermWeight = midterm;
    course.finalWeight = finalWeight;
    return course;
}

bool buildBaseStore(DataStore &store)
{
    return store.addStudent(makeStudent(QStringLiteral("20260001"), QStringLiteral("张三")))
        && store.addStudent(makeStudent(QStringLiteral("20260002"), QStringLiteral("李四")))
        && store.addCourse(makeCourse(QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                      20.0, 20.0, 20.0, 40.0))
        && store.addCourse(makeCourse(QStringLiteral("C002"), QStringLiteral("高等数学"),
                                      30.0, 0.0, 20.0, 50.0, 3.0));
}

bool addExistingScore(DataStore &store,
                      const QString &studentId, const QString &courseId,
                      double usual, double lab, double midterm, double finalExam)
{
    ScoreRecord score;
    score.studentId = studentId;
    score.courseId = courseId;
    score.usual = usual;
    score.lab = lab;
    score.midterm = midterm;
    score.finalExam = finalExam;
    return store.setScore(score);
}

QString expectedHeader()
{
    return QStringLiteral(
        "学号 | 姓名 | 课程号 | 课程名 | 平时 | 实验 | 期中 | 期末 | 总评");
}

QStringList defaultHeaders()
{
    return {
        QStringLiteral("学号"),
        QStringLiteral("姓名"),
        QStringLiteral("课程号"),
        QStringLiteral("课程名"),
        QStringLiteral("平时"),
        QStringLiteral("实验"),
        QStringLiteral("期中"),
        QStringLiteral("期末"),
        QStringLiteral("总评"),
    };
}

QStringList requiredHintLines()
{
    return {
        QStringLiteral("第1行表头：学号 | 姓名 | 课程号 | 课程名 | 平时 | 实验 | 期中 | 期末 | 总评"),
        QStringLiteral("第2行起：每行1条成绩记录，9列均必填；四项成绩范围0–100"),
        QStringLiteral("总评必须等于系统按当前课程权重重算的结果（两位小数）"),
        QStringLiteral("示例：20260001 | 张三 | C001 | C++程序设计 | 80 | 85 | 70 | 90 | 83.00"),
    };
}

bool hintContainsRequiredLines(const QLabel *label)
{
    if (!label) {
        return false;
    }
    const QString text = label->text();
    for (const QString &line : requiredHintLines()) {
        if (!text.contains(line)) {
            return false;
        }
    }
    return true;
}

QVariantList headerRow()
{
    QVariantList row;
    for (const QString &header : defaultHeaders()) {
        row.append(QVariant(header));
    }
    return row;
}

QVariantList validRow(const QString &studentId = QStringLiteral("20260001"),
                      const QString &studentName = QStringLiteral("张三"),
                      const QString &courseId = QStringLiteral("C001"),
                      const QString &courseName = QStringLiteral("C++程序设计"),
                      double usual = 80.0, double lab = 85.0,
                      double midterm = 70.0, double finalExam = 90.0,
                      double total = 83.0)
{
    QVariantList row;
    row << QVariant(studentId) << QVariant(studentName)
        << QVariant(courseId) << QVariant(courseName)
        << QVariant(usual) << QVariant(lab) << QVariant(midterm)
        << QVariant(finalExam) << QVariant(total);
    return row;
}

// 使用 QXlsx 生成真实 .xlsx；字符串显式写为字符串，数字写为数值，
// 无效 QVariant 表示该单元格不写入（用于模拟缺单元格/空白行）。
QString writeXlsx(const QTemporaryDir &dir,
                  const QString &fileName,
                  const QList<QVariantList> &rows,
                  const QString &sheetName = QStringLiteral("成绩明细"))
{
    const QString path = dir.filePath(fileName);
    QFile::remove(path);

    QXlsx::Document document;
    if (!document.addSheet(sheetName)) {
        return QString();
    }
    QXlsx::Worksheet *sheet = document.currentWorksheet();
    if (!sheet) {
        return QString();
    }

    for (int r = 0; r < rows.size(); ++r) {
        const QVariantList &row = rows.at(r);
        for (int c = 0; c < row.size(); ++c) {
            const QVariant &value = row.at(c);
            if (!value.isValid()) {
                continue;
            }
            bool ok = false;
            const int typeId = value.typeId();
            if (typeId == QMetaType::QString) {
                ok = sheet->writeString(r + 1, c + 1, value.toString());
            } else if (typeId == QMetaType::Double) {
                ok = sheet->writeNumeric(r + 1, c + 1, value.toDouble());
            } else if (typeId == QMetaType::Int) {
                ok = sheet->writeNumeric(r + 1, c + 1, value.toInt());
            } else {
                ok = sheet->write(r + 1, c + 1, value);
            }
            if (!ok) {
                return QString();
            }
        }
    }

    if (!document.saveAs(path)) {
        return QString();
    }
    return path;
}

QString writeScoresXlsx(const QTemporaryDir &dir,
                        const QString &fileName,
                        const QList<QVariantList> &dataRows,
                        const QVariantList &header = headerRow())
{
    QList<QVariantList> rows;
    rows << header;
    rows.append(dataRows);
    return writeXlsx(dir, fileName, rows);
}

QString scoresFingerprint(const DataStore &store)
{
    QStringList lines;
    for (const ScoreRecord &score : store.scores()) {
        lines << QStringLiteral("%1|%2|%3|%4|%5|%6")
                     .arg(score.studentId, score.courseId,
                          QString::number(score.usual, 'g', 17),
                          QString::number(score.lab, 'g', 17),
                          QString::number(score.midterm, 'g', 17),
                          QString::number(score.finalExam, 'g', 17));
    }
    std::sort(lines.begin(), lines.end());
    return lines.join(QLatin1Char('\n'));
}

QString fullFingerprint(const DataStore &store)
{
    QStringList lines;
    for (const Student &student : store.students()) {
        lines << QStringLiteral("S|%1|%2|%3|%4")
                     .arg(student.id, student.name,
                          student.className, student.major);
    }
    for (const Course &course : store.courses()) {
        lines << QStringLiteral("C|%1|%2|%3|%4|%5|%6|%7")
                     .arg(course.id, course.name,
                          QString::number(course.credit, 'g', 17),
                          QString::number(course.usualWeight, 'g', 17),
                          QString::number(course.labWeight, 'g', 17),
                          QString::number(course.midtermWeight, 'g', 17),
                          QString::number(course.finalWeight, 'g', 17));
    }
    for (const ScoreRecord &score : store.scores()) {
        lines << QStringLiteral("R|%1|%2|%3|%4|%5|%6")
                     .arg(score.studentId, score.courseId,
                          QString::number(score.usual, 'g', 17),
                          QString::number(score.lab, 'g', 17),
                          QString::number(score.midterm, 'g', 17),
                          QString::number(score.finalExam, 'g', 17));
    }
    const WarningRule rule = store.warningRule();
    lines << QStringLiteral("W|%1|%2|%3")
                 .arg(QString::number(rule.passLine, 'g', 17),
                      QString::number(rule.averageLine, 'g', 17),
                      QString::number(rule.failCountLine));
    return lines.join(QLatin1Char('\n'));
}

struct ClickOutcome
{
    QStringList messages;
    QStringList titles;
    QStringList nameFilters;
    bool sawFileDialog = false;
    bool sawImportDialog = false;
    bool hintInDialog = false;
};

// 通过真实按钮触发导入；自动应答文件对话框和消息框。
ClickOutcome runImport(QWidget &page, bool viaButton, const QString &targetPath)
{
    ClickOutcome outcome;
    bool importDialogHandled = false;
    auto *button = page.findChild<QPushButton *>(
        QStringLiteral("importScoresButton"));
    if (viaButton && !button) {
        outcome.messages << QStringLiteral("<missing importScoresButton>");
        return outcome;
    }

    QTimer closer;
    closer.setInterval(10);
    QObject::connect(&closer, &QTimer::timeout, &page,
                     [&outcome, &importDialogHandled, targetPath]() {
                         const QWidgetList topLevels =
                             QApplication::topLevelWidgets();
                         for (QWidget *widget : topLevels) {
                             if (auto *dialog = qobject_cast<QFileDialog *>(widget)) {
                                 if (!dialog->isVisible()) {
                                     continue;
                                 }
                                 outcome.sawFileDialog = true;
                                 outcome.nameFilters = dialog->nameFilters();
                                 if (targetPath.isEmpty()) {
                                     static_cast<QDialog *>(dialog)->reject();
                                 } else {
                                     dialog->selectFile(targetPath);
                                     static_cast<QDialog *>(dialog)->accept();
                                 }
                             } else if (widget->objectName()
                                            == QStringLiteral("importScoresDialog")
                                        && widget->isVisible()) {
                                 auto *dialog = qobject_cast<QDialog *>(widget);
                                 if (!dialog) {
                                     continue;
                                 }
                                 outcome.sawImportDialog = true;
                                 if (auto *hint = dialog->findChild<QLabel *>(
                                         QStringLiteral("importFormatHintLabel"))) {
                                     outcome.hintInDialog =
                                         hintContainsRequiredLines(hint);
                                 }
                                 if (!importDialogHandled) {
                                     importDialogHandled = true;
                                     if (auto *choose = dialog->findChild<QPushButton *>(
                                             QStringLiteral("chooseImportFileButton"))) {
                                         choose->click();
                                     } else {
                                         dialog->reject();
                                     }
                                 }
                             } else if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                                 if (box->isVisible()) {
                                     outcome.messages.append(box->text());
                                     outcome.titles.append(box->windowTitle());
                                     box->accept();
                                 }
                             }
                         }
                     });

    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &page, [&outcome]() {
        outcome.messages.append(QStringLiteral("<watchdog>"));
        const QWidgetList topLevels = QApplication::topLevelWidgets();
        for (QWidget *widget : topLevels) {
            if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                if (box->isVisible()) {
                    box->accept();
                }
            } else if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                if (dialog->isVisible()) {
                    dialog->reject();
                }
            }
        }
    });

    closer.start();
    watchdog.start(8000);
    if (viaButton) {
        button->click();
    } else {
        QMetaObject::invokeMethod(&page, "importScores", Qt::DirectConnection);
        QTest::qWait(60);
    }
    closer.stop();
    watchdog.stop();
    return outcome;
}

ClickOutcome clickImport(QWidget &page, const QString &targetPath)
{
    return runImport(page, true, targetPath);
}

ClickOutcome invokeImport(QWidget &page)
{
    return runImport(page, false, QString());
}

// 点击普通按钮（保存/删除），自动应答确认框或错误框。
ClickOutcome clickButtonWithDialogs(QWidget &page,
                                    const QString &buttonName,
                                    QMessageBox::StandardButton response)
{
    ClickOutcome outcome;
    auto *button = page.findChild<QPushButton *>(buttonName);
    if (!button) {
        outcome.messages << QStringLiteral("<missing %1>").arg(buttonName);
        return outcome;
    }

    QTimer closer;
    closer.setInterval(10);
    QObject::connect(&closer, &QTimer::timeout, &page,
                     [&outcome, response]() {
                         const QWidgetList topLevels =
                             QApplication::topLevelWidgets();
                         for (QWidget *widget : topLevels) {
                             if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                                 if (!box->isVisible()) {
                                     continue;
                                 }
                                 outcome.messages.append(box->text());
                                 outcome.titles.append(box->windowTitle());
                                 if (QAbstractButton *target =
                                         box->button(response)) {
                                     target->click();
                                 } else {
                                     box->accept();
                                 }
                             } else if (auto *dialog = qobject_cast<QFileDialog *>(widget)) {
                                 if (dialog->isVisible()) {
                                     outcome.sawFileDialog = true;
                                     outcome.nameFilters = dialog->nameFilters();
                                     static_cast<QDialog *>(dialog)->reject();
                                 }
                             }
                         }
                     });

    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &page, [&outcome]() {
        outcome.messages.append(QStringLiteral("<watchdog>"));
        const QWidgetList topLevels = QApplication::topLevelWidgets();
        for (QWidget *widget : topLevels) {
            if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                if (box->isVisible()) {
                    box->accept();
                }
            } else if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                if (dialog->isVisible()) {
                    dialog->reject();
                }
            }
        }
    });

    closer.start();
    watchdog.start(8000);
    button->click();
    closer.stop();
    watchdog.stop();
    return outcome;
}

// 查询统计页导出也通过真实按钮触发，用于成绩导入往返测试。
ClickOutcome clickExportButton(QWidget &page, const QString &targetPath)
{
    ClickOutcome outcome;
    auto *button = page.findChild<QPushButton *>(
        QStringLiteral("exportExcelButton"));
    if (!button) {
        outcome.messages << QStringLiteral("<missing exportExcelButton>");
        return outcome;
    }

    QTimer closer;
    closer.setInterval(10);
    QObject::connect(&closer, &QTimer::timeout, &page,
                     [&outcome, targetPath]() {
                         const QWidgetList topLevels =
                             QApplication::topLevelWidgets();
                         for (QWidget *widget : topLevels) {
                             if (auto *dialog = qobject_cast<QFileDialog *>(widget)) {
                                 if (!dialog->isVisible()) {
                                     continue;
                                 }
                                 outcome.sawFileDialog = true;
                                 outcome.nameFilters = dialog->nameFilters();
                                 if (targetPath.isEmpty()) {
                                     static_cast<QDialog *>(dialog)->reject();
                                 } else {
                                     dialog->selectFile(targetPath);
                                     static_cast<QDialog *>(dialog)->accept();
                                 }
                             } else if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                                 if (box->isVisible()) {
                                     outcome.messages.append(box->text());
                                     outcome.titles.append(box->windowTitle());
                                     box->accept();
                                 }
                             }
                         }
                     });

    QTimer watchdog;
    watchdog.setSingleShot(true);
    QObject::connect(&watchdog, &QTimer::timeout, &page, [&outcome]() {
        outcome.messages.append(QStringLiteral("<watchdog>"));
        const QWidgetList topLevels = QApplication::topLevelWidgets();
        for (QWidget *widget : topLevels) {
            if (auto *box = qobject_cast<QMessageBox *>(widget)) {
                if (box->isVisible()) {
                    box->accept();
                }
            } else if (auto *dialog = qobject_cast<QDialog *>(widget)) {
                if (dialog->isVisible()) {
                    dialog->reject();
                }
            }
        }
    });

    closer.start();
    watchdog.start(8000);
    button->click();
    closer.stop();
    watchdog.stop();
    return outcome;
}

} // namespace

class ScorePageTest : public QObject
{
    Q_OBJECT

private slots:
    void importEntryVisibilityAndFormatHint();
    void studentCannotEnterAndCounselorCannotImport();
    void validImportInsertsWithTrimmedHeaderAndData();
    void validImportUpdatesExistingAndMixedCounts();
    void leadingZeroTextIdsPreserved();
    void queryExportRoundTrip();
    void headerErrorsProvideExpectedHeader();
    void emptyCorruptAndWrongExtensionRejected();
    void blankRowMissingCellAndExtraColumnRejected();
    void rowIdentityErrorsReportRowAndColumn();
    void scoreRangeNonNumericAndTotalMismatch();
    void scoreBoundariesAndTotalRoundingAccepted();
    void duplicateInFileAtomicAndReportsExcelRow();
    void lateFailureLeavesStoreUntouched();
    void cancelImportDoesNothing();
    void legacyEntryFlowRemainsIntact();
    void legacyEmptyAndMissingBaseDataStates();
    void legacyTableLayoutAndSelectionRemainIntact();
};

void ScorePageTest::importEntryVisibilityAndFormatHint()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));

    for (const UserSession &session : {teacherSession(), adminSession()}) {
        ScorePage page(&store, session);
        page.show();
        QTest::qWait(20);

        auto *button = page.findChild<QPushButton *>(
            QStringLiteral("importScoresButton"));
        QVERIFY(button);
        QCOMPARE(button->text(), QStringLiteral("导入"));
        QVERIFY(button->isVisible());
        QVERIFY(button->isEnabled());
        QVERIFY(page.findChild<QLabel *>(
                    QStringLiteral("importFormatHintLabel")) == nullptr);

        const QStringList names{
            QStringLiteral("addScoreButton"),
            QStringLiteral("importScoresButton"),
            QStringLiteral("editScoreButton"),
            QStringLiteral("multiSelectButton"),
            QStringLiteral("scoreDeleteButton"),
        };
        const QStringList texts{
            QStringLiteral("新增"), QStringLiteral("导入"),
            QStringLiteral("编辑"), QStringLiteral("多选"),
            QStringLiteral("删除"),
        };
        int lastX = -1;
        for (int i = 0; i < names.size(); ++i) {
            auto *toolButton = page.findChild<QPushButton *>(names.at(i));
            QVERIFY2(toolButton, qPrintable(names.at(i)));
            QVERIFY(toolButton->isVisible());
            QCOMPARE(toolButton->text(), texts.at(i));
            const int x = toolButton->mapTo(&page, QPoint()).x();
            QVERIFY2(x >= lastX, qPrintable(names.at(i)));
            lastX = x;
        }

        // 点击“导入”先出现带格式提示的窗口，再由该窗口打开文件选择。
        const ClickOutcome dialogOutcome = clickImport(page, QString());
        QVERIFY(dialogOutcome.sawImportDialog);
        QVERIFY(dialogOutcome.hintInDialog);
        QVERIFY(dialogOutcome.sawFileDialog);
        QVERIFY(dialogOutcome.messages.isEmpty());
    }

    {
        ScorePage page(&store, counselorSession());
        page.show();
        QTest::qWait(20);

        auto *button = page.findChild<QPushButton *>(
            QStringLiteral("importScoresButton"));
        auto *save = page.findChild<QPushButton *>(
            QStringLiteral("scoreSaveButton"));
        auto *remove = page.findChild<QPushButton *>(
            QStringLiteral("scoreDeleteButton"));
        QVERIFY(button && save && remove);
        QVERIFY(!button->isVisible());
        QVERIFY(!button->isEnabled());
        QVERIFY(!save->isVisible());
        QVERIFY(!remove->isVisible());
        QVERIFY(page.findChild<QLabel *>(
                    QStringLiteral("importFormatHintLabel")) == nullptr);
        for (const char *name : {"addScoreButton", "editScoreButton",
                                 "multiSelectButton"}) {
            auto *toolButton = page.findChild<QPushButton *>(
                QString::fromLatin1(name));
            QVERIFY2(toolButton, name);
            QVERIFY(!toolButton->isVisible());
        }
    }
}

void ScorePageTest::studentCannotEnterAndCounselorCannotImport()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(addExistingScore(store, QStringLiteral("20260001"),
                             QStringLiteral("C001"), 80.0, 85.0, 70.0, 90.0));

    const UserSession student = makeSession(
        UserRole::Student, QStringLiteral("20260001"), QStringLiteral("张三"));
    QVERIFY(!Permissions::canViewPage(student, Permissions::Page::Scores));
    QVERIFY(!Permissions::canEditScores(student));

    ScorePage page(&store, counselorSession());
    page.show();
    QTest::qWait(20);

    auto *button = page.findChild<QPushButton *>(
        QStringLiteral("importScoresButton"));
    QVERIFY(button);
    QVERIFY(!button->isVisible());
    QVERIFY(!button->isEnabled());

    for (const char *name : {"scoreSaveButton", "scoreDeleteButton"}) {
        auto *widget = page.findChild<QPushButton *>(QString::fromLatin1(name));
        QVERIFY(widget);
        QVERIFY(!widget->isVisible());
    }
    for (const char *name : {"scoreUsualSpin", "scoreLabSpin",
                             "scoreMidtermSpin", "scoreFinalSpin"}) {
        auto *spin = page.findChild<QDoubleSpinBox *>(QString::fromLatin1(name));
        QVERIFY(spin);
        QVERIFY(spin->isReadOnly());
    }
    auto *group = page.findChild<QGroupBox *>(QStringLiteral("scoreEntryGroup"));
    QVERIFY(group);
    QVERIFY(group->title().contains(QStringLiteral("只读")));

    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);
    // 即使绕过隐藏按钮直接调用槽函数，也必须因权限不足直接返回且不弹文件对话框。
    const ClickOutcome outcome = invokeImport(page);
    QVERIFY(!outcome.sawFileDialog);
    QVERIFY2(outcome.messages.isEmpty(),
             qPrintable(outcome.messages.join(QStringLiteral(" | "))));
    QCOMPARE(fullFingerprint(store), before);
    QCOMPARE(spy.count(), 0);
}

void ScorePageTest::validImportInsertsWithTrimmedHeaderAndData()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QVariantList paddedHeader;
    for (const QString &header : defaultHeaders()) {
        paddedHeader << QVariant(QStringLiteral("  ") + header + QStringLiteral("  "));
    }

    QVariantList row1;
    row1 << QVariant(QStringLiteral(" 20260001 ")) << QVariant(QStringLiteral(" 张三 "))
         << QVariant(QStringLiteral(" C001 ")) << QVariant(QStringLiteral(" C++程序设计 "))
         << QVariant(80.0) << QVariant(85.0) << QVariant(70.0) << QVariant(90.0)
         << QVariant(83.0);
    QVariantList row2;
    row2 << QVariant(QStringLiteral("20260002")) << QVariant(QStringLiteral("李四"))
         << QVariant(QStringLiteral("C002")) << QVariant(QStringLiteral("高等数学"))
         << QVariant(70.0) << QVariant(60.0) << QVariant(55.0) << QVariant(65.0)
         << QVariant(64.5);

    const QString path = writeXlsx(tempDir, QStringLiteral("valid_trimmed.xlsx"),
                                   {paddedHeader, row1, row2});
    QVERIFY(!path.isEmpty());

    const ClickOutcome outcome = clickImport(page, path);
    QVERIFY(outcome.sawImportDialog);
    QVERIFY(outcome.hintInDialog);
    QVERIFY(outcome.sawFileDialog);
    QVERIFY2(outcome.nameFilters.contains(QStringLiteral("Excel 工作簿 (*.xlsx)")),
             qPrintable(outcome.nameFilters.join(QStringLiteral(" | "))));
    QCOMPARE(outcome.messages.size(), 1);
    QCOMPARE(outcome.titles.first(), QStringLiteral("导入成功"));
    QCOMPARE(outcome.messages.first(), QStringLiteral("新增 2 条、更新 0 条"));

    QCOMPARE(int(store.students().size()), 2);
    QCOMPARE(int(store.courses().size()), 2);
    QCOMPARE(int(store.scores().size()), 2);

    const ScoreRecord *first = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(first);
    QCOMPARE(first->usual, 80.0);
    QCOMPARE(first->lab, 85.0);
    QCOMPARE(first->midterm, 70.0);
    QCOMPARE(first->finalExam, 90.0);
    QCOMPARE(QString::number(store.totalScore(*first), 'f', 2), QStringLiteral("83.00"));

    const ScoreRecord *second = store.findScore(QStringLiteral("20260002"), QStringLiteral("C002"));
    QVERIFY(second);
    QCOMPARE(second->usual, 70.0);
    QCOMPARE(second->lab, 60.0);
    QCOMPARE(second->midterm, 55.0);
    QCOMPARE(second->finalExam, 65.0);
    QCOMPARE(QString::number(store.totalScore(*second), 'f', 2), QStringLiteral("64.50"));

    auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    auto *feedback = page.findChild<QLabel *>(QStringLiteral("scoreFeedbackLabel"));
    auto *total = page.findChild<QLabel *>(QStringLiteral("scoreTotalLabel"));
    auto *usual = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreUsualSpin"));
    QVERIFY(table && feedback && total && usual);
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(table->item(0, 8)->text(), QStringLiteral("83.00"));
    QCOMPARE(table->item(1, 8)->text(), QStringLiteral("64.50"));
    QVERIFY(feedback->text().contains(QStringLiteral("新增 2 条、更新 0 条")));
    // 导入发出 changed 后刷新，并保留当前选择：默认第一条应显示导入的成绩。
    QCOMPARE(total->text(), QStringLiteral("83.00"));
    QCOMPARE(usual->value(), 80.0);
}

void ScorePageTest::validImportUpdatesExistingAndMixedCounts()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("20260003"), QStringLiteral("王五"))));
    QVERIFY(addExistingScore(store, QStringLiteral("20260001"), QStringLiteral("C001"),
                             10.0, 20.0, 30.0, 40.0));
    QVERIFY(addExistingScore(store, QStringLiteral("20260002"), QStringLiteral("C002"),
                             50.0, 60.0, 70.0, 80.0));
    QVERIFY(addExistingScore(store, QStringLiteral("20260003"), QStringLiteral("C001"),
                             10.0, 0.0, 0.0, 0.0));

    ScorePage page(&store, adminSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QVariantList updateC001;
    updateC001 << QVariant(QStringLiteral("20260001")) << QVariant(QStringLiteral("张三"))
               << QVariant(QStringLiteral("C001")) << QVariant(QStringLiteral("C++程序设计"))
               << QVariant(90.0) << QVariant(80.0) << QVariant(70.0) << QVariant(60.0)
               << QVariant(72.0);
    QVariantList updateC002;
    updateC002 << QVariant(QStringLiteral("20260002")) << QVariant(QStringLiteral("李四"))
               << QVariant(QStringLiteral("C002")) << QVariant(QStringLiteral("高等数学"))
               << QVariant(100.0) << QVariant(0.0) << QVariant(90.0) << QVariant(80.0)
               << QVariant(88.0);
    QVariantList insertNew;
    insertNew << QVariant(QStringLiteral("20260001")) << QVariant(QStringLiteral("张三"))
              << QVariant(QStringLiteral("C002")) << QVariant(QStringLiteral("高等数学"))
              << QVariant(60.0) << QVariant(0.0) << QVariant(70.0) << QVariant(80.0)
              << QVariant(72.0);

    const QString path = writeScoresXlsx(tempDir, QStringLiteral("mixed_upsert.xlsx"),
                                         {updateC001, updateC002, insertNew});
    QVERIFY(!path.isEmpty());

    const ClickOutcome outcome = clickImport(page, path);
    QCOMPARE(outcome.messages.size(), 1);
    QCOMPARE(outcome.messages.first(), QStringLiteral("新增 1 条、更新 2 条"));
    QCOMPARE(int(store.scores().size()), 4);

    int matchingCount = 0;
    for (const ScoreRecord &score : store.scores()) {
        if (score.studentId == QStringLiteral("20260001")
            && score.courseId == QStringLiteral("C001")) {
            ++matchingCount;
        }
    }
    QCOMPARE(matchingCount, 1);

    const ScoreRecord *c001 = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(c001);
    QCOMPARE(c001->usual, 90.0);
    QCOMPARE(c001->lab, 80.0);
    QCOMPARE(c001->midterm, 70.0);
    QCOMPARE(c001->finalExam, 60.0);
    QCOMPARE(QString::number(store.totalScore(*c001), 'f', 2), QStringLiteral("72.00"));

    const ScoreRecord *c002 = store.findScore(QStringLiteral("20260002"), QStringLiteral("C002"));
    QVERIFY(c002);
    QCOMPARE(c002->usual, 100.0);
    QCOMPARE(c002->lab, 0.0);
    QCOMPARE(c002->midterm, 90.0);
    QCOMPARE(c002->finalExam, 80.0);
    QCOMPARE(QString::number(store.totalScore(*c002), 'f', 2), QStringLiteral("88.00"));

    const ScoreRecord *inserted = store.findScore(QStringLiteral("20260001"), QStringLiteral("C002"));
    QVERIFY(inserted);
    QCOMPARE(inserted->usual, 60.0);
    QCOMPARE(inserted->lab, 0.0);
    QCOMPARE(inserted->midterm, 70.0);
    QCOMPARE(inserted->finalExam, 80.0);
    QCOMPARE(QString::number(store.totalScore(*inserted), 'f', 2), QStringLiteral("72.00"));

    // 不在导入文件中的已有记录保持不变。
    const ScoreRecord *untouched = store.findScore(QStringLiteral("20260003"), QStringLiteral("C001"));
    QVERIFY(untouched);
    QCOMPARE(untouched->usual, 10.0);
    QCOMPARE(untouched->lab, 0.0);
    QCOMPARE(untouched->midterm, 0.0);
    QCOMPARE(untouched->finalExam, 0.0);

    auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    QVERIFY(table);
    QCOMPARE(table->rowCount(), 4);
}

void ScorePageTest::leadingZeroTextIdsPreserved()
{
    DataStore store;
    QVERIFY(store.addStudent(makeStudent(QStringLiteral("001234"), QStringLiteral("赵六"))));
    QVERIFY(store.addCourse(makeCourse(QStringLiteral("0007"), QStringLiteral("程序设计"),
                                       20.0, 20.0, 20.0, 40.0, 2.0)));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    QVariantList row;
    row << QVariant(QStringLiteral("001234")) << QVariant(QStringLiteral("赵六"))
        << QVariant(QStringLiteral("0007")) << QVariant(QStringLiteral("程序设计"))
        << QVariant(80.0) << QVariant(85.0) << QVariant(70.0) << QVariant(90.0)
        << QVariant(83.0);
    const QString path = writeScoresXlsx(tempDir, QStringLiteral("leading_zero.xlsx"), {row});
    QVERIFY(!path.isEmpty());

    const ClickOutcome outcome = clickImport(page, path);
    QCOMPARE(outcome.messages.size(), 1);
    QCOMPARE(outcome.messages.first(), QStringLiteral("新增 1 条、更新 0 条"));
    QVERIFY(store.findScore(QStringLiteral("001234"), QStringLiteral("0007")) != nullptr);
    QVERIFY(store.findScore(QStringLiteral("1234"), QStringLiteral("7")) == nullptr);
    QCOMPARE(int(store.scores().size()), 1);
}

void ScorePageTest::queryExportRoundTrip()
{
    DataStore sourceStore;
    QVERIFY(buildBaseStore(sourceStore));
    QVERIFY(addExistingScore(sourceStore, QStringLiteral("20260001"), QStringLiteral("C001"),
                             80.0, 85.0, 70.0, 90.0));
    QVERIFY(addExistingScore(sourceStore, QStringLiteral("20260001"), QStringLiteral("C002"),
                             75.0, 0.0, 65.0, 78.0));
    QVERIFY(addExistingScore(sourceStore, QStringLiteral("20260002"), QStringLiteral("C001"),
                             70.0, 60.0, 55.0, 65.0));
    QVERIFY(addExistingScore(sourceStore, QStringLiteral("20260002"), QStringLiteral("C002"),
                             40.0, 0.0, 35.0, 45.0));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString exportPath = tempDir.filePath(QStringLiteral("query_export.xlsx"));

    {
        QueryPage queryPage(&sourceStore, adminSession());
        queryPage.show();
        QTest::qWait(30);
        const ClickOutcome exportOutcome = clickExportButton(queryPage, exportPath);
        QVERIFY(exportOutcome.sawFileDialog);
        QVERIFY2(QFile::exists(exportPath), "查询统计页没有生成导出文件");
        QVERIFY2(exportOutcome.titles.contains(QStringLiteral("导出成功")),
                 qPrintable(exportOutcome.titles.join(QStringLiteral(" | "))));
        QVERIFY2(exportOutcome.messages.join(QStringLiteral(" | "))
                     .contains(QStringLiteral("已导出")),
                 qPrintable(exportOutcome.messages.join(QStringLiteral(" | "))));
    }

    // 确认导出文件确实使用“成绩明细”工作表和约定的九列表头。
    {
        QXlsx::Document exported(exportPath);
        QVERIFY(exported.isLoadPackage());
        QCOMPARE(exported.sheetNames(), QStringList{QStringLiteral("成绩明细")});
        const QStringList headers = defaultHeaders();
        for (int column = 0; column < headers.size(); ++column) {
            QCOMPARE(exported.read(1, column + 1).toString(), headers.at(column));
        }
        QCOMPARE(exported.read(2, 5).toDouble(), 80.0);
        QCOMPARE(QString::number(sourceStore.totalScore(*sourceStore.findScore(
                                       QStringLiteral("20260001"), QStringLiteral("C001"))),
                                 'f', 2),
                 QStringLiteral("83.00"));
    }

    DataStore importStore;
    QVERIFY(buildBaseStore(importStore));
    ScorePage importPage(&importStore, teacherSession());
    importPage.show();
    QTest::qWait(20);

    const ClickOutcome importOutcome = clickImport(importPage, exportPath);
    QCOMPARE(importOutcome.messages.size(), 1);
    QCOMPARE(importOutcome.messages.first(), QStringLiteral("新增 4 条、更新 0 条"));
    QCOMPARE(int(importStore.scores().size()), 4);
    QCOMPARE(scoresFingerprint(importStore), scoresFingerprint(sourceStore));
}

void ScorePageTest::headerErrorsProvideExpectedHeader()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    const auto verifyHeaderError =
        [&](const QString &fileName, const QList<QVariantList> &rows,
            const QStringList &mustContain) {
            const QString path = writeXlsx(tempDir, fileName, rows);
            QVERIFY2(!path.isEmpty(), qPrintable(fileName));
            const ClickOutcome outcome = clickImport(page, path);
            QCOMPARE(outcome.messages.size(), 1);
            const QString message = outcome.messages.first();
            QCOMPARE(outcome.titles.first(), QStringLiteral("导入失败"));
            QVERIFY2(message.contains(expectedHeader()), qPrintable(message));
            QVERIFY2(message.contains(QStringLiteral("第 1 行")), qPrintable(message));
            for (const QString &part : mustContain) {
                QVERIFY2(message.contains(part), qPrintable(message));
            }
            QCOMPARE(fullFingerprint(store), before);
            QCOMPARE(spy.count(), 0);
        };

    {
        QVariantList renamed = headerRow();
        renamed[4] = QVariant(QStringLiteral("平时成绩"));
        verifyHeaderError(QStringLiteral("header_renamed.xlsx"),
                          {renamed, validRow()},
                          {QStringLiteral("第 5 列"), QStringLiteral("平时"),
                           QStringLiteral("平时成绩"), QStringLiteral("不符")});
    }
    {
        QVariantList missing = headerRow();
        missing.removeLast();
        verifyHeaderError(QStringLiteral("header_missing.xlsx"),
                          {missing, validRow()},
                          {QStringLiteral("缺少"), QStringLiteral("总评")});
    }
    {
        QVariantList swapped = headerRow();
        std::swap(swapped[1], swapped[2]);
        verifyHeaderError(QStringLiteral("header_swapped.xlsx"),
                          {swapped, validRow()},
                          {QStringLiteral("顺序"), QStringLiteral("第 2 列"),
                           QStringLiteral("姓名"), QStringLiteral("课程号")});
    }
    {
        QVariantList extraHeader = headerRow();
        extraHeader << QVariant(QStringLiteral("备注"));
        QVariantList row = validRow();
        row << QVariant(QStringLiteral("额外列"));
        verifyHeaderError(QStringLiteral("header_extra.xlsx"),
                          {extraHeader, row},
                          {QStringLiteral("多出"), QStringLiteral("第 10 列"),
                           QStringLiteral("备注")});
    }
}

void ScorePageTest::emptyCorruptAndWrongExtensionRejected()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    const auto verifyFailure =
        [&](const QString &path, bool requireHeader, const QStringList &mustContain) {
            QVERIFY2(!path.isEmpty(), "测试文件生成失败");
            const ClickOutcome outcome = clickImport(page, path);
            QCOMPARE(outcome.messages.size(), 1);
            QCOMPARE(outcome.titles.first(), QStringLiteral("导入失败"));
            const QString message = outcome.messages.first();
            if (requireHeader) {
                QVERIFY2(message.contains(expectedHeader()), qPrintable(message));
            }
            for (const QString &part : mustContain) {
                QVERIFY2(message.contains(part), qPrintable(message));
            }
            QCOMPARE(fullFingerprint(store), before);
            QCOMPARE(spy.count(), 0);
        };

    // 合法但完全空白的工作表。
    const QString emptyPath = writeXlsx(tempDir, QStringLiteral("empty_sheet.xlsx"), {});
    verifyFailure(emptyPath, true, {QStringLiteral("空")});

    // 只有表头，没有数据行。
    const QString headerOnlyPath = writeXlsx(tempDir, QStringLiteral("header_only.xlsx"), {headerRow()});
    verifyFailure(headerOnlyPath, true, {QStringLiteral("没有数据行")});

    // 零字节与损坏文件都必须报错且不崩溃。
    const QString zeroPath = tempDir.filePath(QStringLiteral("zero_bytes.xlsx"));
    {
        QFile zeroFile(zeroPath);
        QVERIFY(zeroFile.open(QIODevice::WriteOnly));
        zeroFile.close();
    }
    verifyFailure(zeroPath, true, {QStringLiteral("无法读取")});

    const QString corruptPath = tempDir.filePath(QStringLiteral("corrupt.xlsx"));
    {
        QFile corruptFile(corruptPath);
        QVERIFY(corruptFile.open(QIODevice::WriteOnly));
        corruptFile.write("this is not an xlsx workbook");
        corruptFile.close();
    }
    verifyFailure(corruptPath, true, {QStringLiteral("无法读取")});

    // 内容合法但扩展名不是 .xlsx：页面在读取前拒绝。
    const QString validPath = writeScoresXlsx(tempDir, QStringLiteral("valid_for_copy.xlsx"), {validRow()});
    QVERIFY(!validPath.isEmpty());
    const QString wrongSuffixPath = tempDir.filePath(QStringLiteral("scores.csv"));
    QVERIFY(QFile::copy(validPath, wrongSuffixPath));
    verifyFailure(wrongSuffixPath, false,
                  {QStringLiteral("仅支持"), QStringLiteral(".xlsx")});
}

void ScorePageTest::blankRowMissingCellAndExtraColumnRejected()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    const auto verifyFormatError =
        [&](const QString &fileName, const QList<QVariantList> &rows,
            const QStringList &mustContain) {
            const QString path = writeXlsx(tempDir, fileName, rows);
            QVERIFY2(!path.isEmpty(), qPrintable(fileName));
            const ClickOutcome outcome = clickImport(page, path);
            QCOMPARE(outcome.messages.size(), 1);
            const QString message = outcome.messages.first();
            QVERIFY2(message.contains(expectedHeader()), qPrintable(message));
            for (const QString &part : mustContain) {
                QVERIFY2(message.contains(part), qPrintable(message));
            }
            QCOMPARE(fullFingerprint(store), before);
            QCOMPARE(spy.count(), 0);
        };

    // 数据区第 3 行是空白行（没有写入任何单元格，但仍位于已用区域内）。
    verifyFormatError(
        QStringLiteral("blank_middle_row.xlsx"),
        {headerRow(), validRow(), QVariantList(),
         validRow(QStringLiteral("20260002"), QStringLiteral("李四"),
                  QStringLiteral("C002"), QStringLiteral("高等数学"),
                  70.0, 60.0, 55.0, 65.0, 64.5)},
        {QStringLiteral("第 3 行"), QStringLiteral("空")});

    {
        QVariantList missingLab = validRow();
        missingLab[5] = QVariant(); // “实验”单元格缺失
        verifyFormatError(QStringLiteral("missing_lab.xlsx"),
                          {headerRow(), missingLab},
                          {QStringLiteral("第 2 行"), QStringLiteral("实验"),
                           QStringLiteral("空")});
    }
    {
        QVariantList missingTotal = validRow();
        missingTotal[8] = QVariant(); // “总评”单元格缺失
        verifyFormatError(QStringLiteral("missing_total.xlsx"),
                          {headerRow(), missingTotal},
                          {QStringLiteral("第 2 行"), QStringLiteral("总评"),
                           QStringLiteral("空")});
    }
    {
        QVariantList blankName = validRow();
        blankName[1] = QVariant(QStringLiteral("   ")); // 去空白后为空
        verifyFormatError(QStringLiteral("blank_name.xlsx"),
                          {headerRow(), blankName},
                          {QStringLiteral("第 2 行"), QStringLiteral("姓名"),
                           QStringLiteral("空")});
    }
    {
        QVariantList extraData = validRow();
        extraData << QVariant(QStringLiteral("多余"));
        verifyFormatError(QStringLiteral("extra_data_column.xlsx"),
                          {headerRow(), extraData},
                          {QStringLiteral("第 2 行"), QStringLiteral("第 10 列"),
                           QStringLiteral("多余")});
    }
}

void ScorePageTest::rowIdentityErrorsReportRowAndColumn()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);
    int caseNumber = 0;

    const auto verifyRowError =
        [&](const QList<QVariantList> &rows, const QStringList &mustContain) {
            const QString path = writeScoresXlsx(
                tempDir, QStringLiteral("identity_%1.xlsx").arg(++caseNumber), rows);
            QVERIFY2(!path.isEmpty(), "测试文件生成失败");
            const ClickOutcome outcome = clickImport(page, path);
            QCOMPARE(outcome.messages.size(), 1);
            const QString message = outcome.messages.first();
            for (const QString &part : mustContain) {
                QVERIFY2(message.contains(part), qPrintable(message));
            }
            QCOMPARE(fullFingerprint(store), before);
            QCOMPARE(spy.count(), 0);
        };

    {
        QVariantList row = validRow();
        row[1] = QVariant(QStringLiteral("李四")); // 姓名与学号不匹配
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("姓名"),
                               QStringLiteral("不一致"), QStringLiteral("张三"),
                               QStringLiteral("李四")});
    }
    {
        QVariantList row = validRow();
        row[3] = QVariant(QStringLiteral("大学物理")); // 课程名与课程号不匹配
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("课程名"),
                               QStringLiteral("不一致"), QStringLiteral("C++程序设计"),
                               QStringLiteral("大学物理")});
    }
    {
        QVariantList row = validRow();
        row[0] = QVariant(QStringLiteral("99999999")); // 未知学号
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("学号"),
                               QStringLiteral("不存在"), QStringLiteral("99999999")});
    }
    {
        QVariantList row = validRow();
        row[2] = QVariant(QStringLiteral("C999")); // 未知课程号
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("课程号"),
                               QStringLiteral("不存在"), QStringLiteral("C999")});
    }
    {
        QVariantList row = validRow();
        row[1] = QVariant(QStringLiteral("   ")); // 姓名去空白后为空
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("姓名"),
                               QStringLiteral("空")});
    }
    {
        // 第 2 行合法，第 3 行学号不存在：错误必须指向 Excel 第 3 行。
        QVariantList badRow = validRow();
        badRow[0] = QVariant(QStringLiteral("88888888"));
        verifyRowError({validRow(), badRow},
                       {QStringLiteral("第 3 行"), QStringLiteral("学号"),
                        QStringLiteral("不存在"), QStringLiteral("88888888")});
    }
}

void ScorePageTest::scoreRangeNonNumericAndTotalMismatch()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);
    int caseNumber = 0;

    const auto verifyRowError =
        [&](const QList<QVariantList> &rows, const QStringList &mustContain) {
            const QString path = writeScoresXlsx(
                tempDir, QStringLiteral("score_%1.xlsx").arg(++caseNumber), rows);
            QVERIFY2(!path.isEmpty(), "测试文件生成失败");
            const ClickOutcome outcome = clickImport(page, path);
            QCOMPARE(outcome.messages.size(), 1);
            const QString message = outcome.messages.first();
            for (const QString &part : mustContain) {
                QVERIFY2(message.contains(part), qPrintable(message));
            }
            QCOMPARE(fullFingerprint(store), before);
            QCOMPARE(spy.count(), 0);
        };

    const QStringList processNames{
        QStringLiteral("平时"), QStringLiteral("实验"),
        QStringLiteral("期中"), QStringLiteral("期末")};
    for (int offset = 0; offset < processNames.size(); ++offset) {
        const int columnIndex = 4 + offset;
        const QString &columnName = processNames.at(offset);

        QVariantList tooHigh = validRow();
        tooHigh[columnIndex] = QVariant(100.01);
        verifyRowError({tooHigh}, {QStringLiteral("第 2 行"), columnName,
                                   QStringLiteral("0–100"), QStringLiteral("100.01")});

        QVariantList tooLow = validRow();
        tooLow[columnIndex] = QVariant(-0.01);
        verifyRowError({tooLow}, {QStringLiteral("第 2 行"), columnName,
                                  QStringLiteral("0–100"), QStringLiteral("-0.01")});
    }

    {
        QVariantList row = validRow();
        row[4] = QVariant(QStringLiteral("abc"));
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("平时"),
                               QStringLiteral("数字"), QStringLiteral("有效")});
    }
    {
        QVariantList row = validRow();
        row[4] = QVariant(QStringLiteral("80%"));
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("平时"),
                               QStringLiteral("数字")});
    }
    {
        QVariantList row = validRow();
        row[5] = QVariant(QStringLiteral("优秀"));
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("实验"),
                               QStringLiteral("数字")});
    }
    {
        QVariantList row = validRow();
        row[8] = QVariant(QStringLiteral("优秀"));
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("总评"),
                               QStringLiteral("数字")});
    }
    {
        QVariantList row = validRow();
        row[8] = QVariant(83.01);
        verifyRowError({row}, {QStringLiteral("第 2 行"), QStringLiteral("总评"),
                               QStringLiteral("不一致"), QStringLiteral("83.01"),
                               QStringLiteral("83.00")});
    }
}

void ScorePageTest::scoreBoundariesAndTotalRoundingAccepted()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QVariantList zeroRow = validRow(QStringLiteral("20260001"), QStringLiteral("张三"),
                                    QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                    0.0, 0.0, 0.0, 0.0, 0.0);
    QVariantList hundredRow = validRow(QStringLiteral("20260002"), QStringLiteral("李四"),
                                       QStringLiteral("C002"), QStringLiteral("高等数学"),
                                       100.0, 100.0, 100.0, 100.0, 100.0);
    // 文件总评 83.004 的两位小数显示值为 83.00，与系统重算显示值一致，应接受。
    QVariantList roundedRow = validRow(QStringLiteral("20260002"), QStringLiteral("李四"),
                                       QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                       80.0, 85.0, 70.0, 90.0, 83.004);

    const QString path = writeScoresXlsx(
        tempDir, QStringLiteral("boundaries.xlsx"), {zeroRow, hundredRow, roundedRow});
    QVERIFY(!path.isEmpty());

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    const ClickOutcome outcome = clickImport(page, path);
    QCOMPARE(outcome.messages.size(), 1);
    QCOMPARE(outcome.messages.first(), QStringLiteral("新增 3 条、更新 0 条"));
    QCOMPARE(int(store.scores().size()), 3);

    const ScoreRecord *zero = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(zero);
    QCOMPARE(zero->usual, 0.0);
    QCOMPARE(zero->lab, 0.0);
    QCOMPARE(zero->midterm, 0.0);
    QCOMPARE(zero->finalExam, 0.0);
    QCOMPARE(QString::number(store.totalScore(*zero), 'f', 2), QStringLiteral("0.00"));

    const ScoreRecord *hundred = store.findScore(QStringLiteral("20260002"), QStringLiteral("C002"));
    QVERIFY(hundred);
    QCOMPARE(hundred->usual, 100.0);
    QCOMPARE(hundred->lab, 100.0);
    QCOMPARE(hundred->midterm, 100.0);
    QCOMPARE(hundred->finalExam, 100.0);
    QCOMPARE(QString::number(store.totalScore(*hundred), 'f', 2), QStringLiteral("100.00"));

    const ScoreRecord *rounded = store.findScore(QStringLiteral("20260002"), QStringLiteral("C001"));
    QVERIFY(rounded);
    QCOMPARE(rounded->usual, 80.0);
    QCOMPARE(QString::number(store.totalScore(*rounded), 'f', 2), QStringLiteral("83.00"));
}

void ScorePageTest::duplicateInFileAtomicAndReportsExcelRow()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(addExistingScore(store, QStringLiteral("20260002"), QStringLiteral("C001"),
                             50.0, 50.0, 50.0, 50.0));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    // 第 2 行新增，第 3 行更新已有，第 4 行与第 2 行重复（都通过页面校验，由接口报错）。
    QVariantList firstOccurrence = validRow();
    QVariantList updateExisting = validRow(QStringLiteral("20260002"), QStringLiteral("李四"),
                                           QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                           100.0, 100.0, 100.0, 100.0, 100.0);
    QVariantList duplicate = validRow(QStringLiteral("20260001"), QStringLiteral("张三"),
                                      QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                      10.0, 20.0, 30.0, 40.0, 28.0);
    const QString path = writeScoresXlsx(
        tempDir, QStringLiteral("duplicate.xlsx"),
        {firstOccurrence, updateExisting, duplicate});
    QVERIFY(!path.isEmpty());

    const ClickOutcome outcome = clickImport(page, path);
    QCOMPARE(outcome.messages.size(), 1);
    QCOMPARE(outcome.titles.first(), QStringLiteral("导入失败"));
    const QString message = outcome.messages.first();
    QVERIFY2(message.startsWith(QStringLiteral("第 4 行：")), qPrintable(message));
    for (const QString &part : {QStringLiteral("重复"), QStringLiteral("20260001"),
                                QStringLiteral("C001"), QStringLiteral("首次出现")}) {
        QVERIFY2(message.contains(part), qPrintable(message));
    }

    // 整批原子：新增和更新都不得生效，也不得发出 changed。
    QCOMPARE(fullFingerprint(store), before);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(int(store.scores().size()), 1);
    const ScoreRecord *existing = store.findScore(QStringLiteral("20260002"), QStringLiteral("C001"));
    QVERIFY(existing);
    QCOMPARE(existing->usual, 50.0);
    QCOMPARE(existing->lab, 50.0);
    QCOMPARE(existing->midterm, 50.0);
    QCOMPARE(existing->finalExam, 50.0);
    QVERIFY(store.findScore(QStringLiteral("20260001"), QStringLiteral("C001")) == nullptr);
}

void ScorePageTest::lateFailureLeavesStoreUntouched()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(addExistingScore(store, QStringLiteral("20260001"), QStringLiteral("C001"),
                             10.0, 20.0, 30.0, 40.0));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    QVariantList newValid = validRow(QStringLiteral("20260002"), QStringLiteral("李四"),
                                     QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                     80.0, 85.0, 70.0, 90.0, 83.0);
    QVariantList updateValid = validRow(QStringLiteral("20260001"), QStringLiteral("张三"),
                                        QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                        90.0, 80.0, 70.0, 60.0, 72.0);
    QVariantList lateInvalid = validRow(QStringLiteral("20260002"), QStringLiteral("王五"),
                                        QStringLiteral("C002"), QStringLiteral("高等数学"),
                                        70.0, 60.0, 55.0, 65.0, 64.5);
    const QString path = writeScoresXlsx(
        tempDir, QStringLiteral("late_failure.xlsx"),
        {newValid, updateValid, lateInvalid});
    QVERIFY(!path.isEmpty());

    const ClickOutcome outcome = clickImport(page, path);
    QCOMPARE(outcome.messages.size(), 1);
    const QString message = outcome.messages.first();
    for (const QString &part : {QStringLiteral("第 4 行"), QStringLiteral("姓名"),
                                QStringLiteral("不一致")}) {
        QVERIFY2(message.contains(part), qPrintable(message));
    }

    // 前面已通过校验的两行不得写入：无新增、无更新、无信号。
    QCOMPARE(fullFingerprint(store), before);
    QCOMPARE(spy.count(), 0);
    QCOMPARE(int(store.scores().size()), 1);
    QVERIFY(store.findScore(QStringLiteral("20260002"), QStringLiteral("C001")) == nullptr);
    const ScoreRecord *existing = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(existing);
    QCOMPARE(existing->usual, 10.0);
    QCOMPARE(existing->lab, 20.0);
    QCOMPARE(existing->midterm, 30.0);
    QCOMPARE(existing->finalExam, 40.0);
}

void ScorePageTest::cancelImportDoesNothing()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(addExistingScore(store, QStringLiteral("20260001"), QStringLiteral("C001"),
                             80.0, 85.0, 70.0, 90.0));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);
    const QString before = fullFingerprint(store);
    QSignalSpy spy(&store, &DataStore::changed);

    const ClickOutcome outcome = clickImport(page, QString());
    QVERIFY(outcome.sawFileDialog);
    QVERIFY2(outcome.nameFilters.contains(QStringLiteral("Excel 工作簿 (*.xlsx)")),
             qPrintable(outcome.nameFilters.join(QStringLiteral(" | "))));
    QVERIFY2(outcome.messages.isEmpty(),
             qPrintable(outcome.messages.join(QStringLiteral(" | "))));
    QCOMPARE(fullFingerprint(store), before);
    QCOMPARE(spy.count(), 0);
}

void ScorePageTest::legacyEntryFlowRemainsIntact()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));

    ScorePage page(&store, teacherSession());
    page.show();
    QTest::qWait(20);

    auto *studentCombo = page.findChild<QComboBox *>(QStringLiteral("scoreStudentCombo"));
    auto *courseCombo = page.findChild<QComboBox *>(QStringLiteral("scoreCourseCombo"));
    auto *usual = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreUsualSpin"));
    auto *lab = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreLabSpin"));
    auto *midterm = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreMidtermSpin"));
    auto *finalExam = page.findChild<QDoubleSpinBox *>(QStringLiteral("scoreFinalSpin"));
    auto *total = page.findChild<QLabel *>(QStringLiteral("scoreTotalLabel"));
    auto *hint = page.findChild<QLabel *>(QStringLiteral("scoreHintLabel"));
    auto *feedback = page.findChild<QLabel *>(QStringLiteral("scoreFeedbackLabel"));
    auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
    auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
    auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    QVERIFY(studentCombo && courseCombo && usual && lab && midterm && finalExam
            && total && hint && feedback && save && remove && table);

    QCOMPARE(studentCombo->count(), 2);
    QCOMPARE(courseCombo->count(), 2);
    QCOMPARE(studentCombo->currentText(), QStringLiteral("20260001 张三"));
    QCOMPARE(courseCombo->currentText(), QStringLiteral("C001 C++程序设计"));
    QVERIFY(hint->isHidden());
    QVERIFY(save->isEnabled());
    QVERIFY(!remove->isEnabled());

    for (QDoubleSpinBox *spin : {usual, lab, midterm, finalExam}) {
        QCOMPARE(spin->minimum(), 0.0);
        QCOMPARE(spin->maximum(), 100.0);
        QCOMPARE(spin->value(), 0.0);
    }
    QCOMPARE(total->text(), QStringLiteral("0.00"));

    usual->setValue(80.0);
    lab->setValue(85.0);
    midterm->setValue(70.0);
    finalExam->setValue(90.0);
    QCOMPARE(total->text(), QStringLiteral("83.00"));
    QVERIFY(store.scores().empty());

    const ClickOutcome saveOutcome =
        clickButtonWithDialogs(page, QStringLiteral("scoreSaveButton"), QMessageBox::Ok);
    QVERIFY2(saveOutcome.messages.isEmpty(),
             qPrintable(saveOutcome.messages.join(QStringLiteral(" | "))));
    QCOMPARE(int(store.scores().size()), 1);
    const ScoreRecord *saved = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(saved);
    QCOMPARE(saved->usual, 80.0);
    QCOMPARE(saved->lab, 85.0);
    QCOMPARE(saved->midterm, 70.0);
    QCOMPARE(saved->finalExam, 90.0);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("20260001"));
    QCOMPARE(table->item(0, 1)->text(), QStringLiteral("张三"));
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("C001"));
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("C++程序设计"));
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("80.00"));
    QCOMPARE(table->item(0, 5)->text(), QStringLiteral("85.00"));
    QCOMPARE(table->item(0, 6)->text(), QStringLiteral("70.00"));
    QCOMPARE(table->item(0, 7)->text(), QStringLiteral("90.00"));
    QCOMPARE(table->item(0, 8)->text(), QStringLiteral("83.00"));
    QVERIFY(remove->isEnabled());
    QVERIFY(!feedback->text().isEmpty());

    // 修改已有成绩：更新而不是新增。
    usual->setValue(90.0);
    lab->setValue(90.0);
    midterm->setValue(90.0);
    finalExam->setValue(100.0);
    QCOMPARE(total->text(), QStringLiteral("94.00"));
    save->click();
    QCOMPARE(int(store.scores().size()), 1);
    saved = store.findScore(QStringLiteral("20260001"), QStringLiteral("C001"));
    QVERIFY(saved);
    QCOMPARE(saved->usual, 90.0);
    QCOMPARE(saved->finalExam, 100.0);
    QCOMPARE(table->item(0, 8)->text(), QStringLiteral("94.00"));

    // 修改课程权重后，当前总评和成绩表总评都刷新，选择保持不变。
    Course updated = *store.findCourse(QStringLiteral("C001"));
    updated.usualWeight = 30.0;
    updated.labWeight = 0.0;
    updated.midtermWeight = 20.0;
    updated.finalWeight = 50.0;
    QVERIFY(store.updateCourse(updated));
    QCOMPARE(studentCombo->currentText(), QStringLiteral("20260001 张三"));
    QCOMPARE(courseCombo->currentText(), QStringLiteral("C001 C++程序设计"));
    QCOMPARE(usual->value(), 90.0);
    QCOMPARE(lab->value(), 90.0);
    QCOMPARE(midterm->value(), 90.0);
    QCOMPARE(finalExam->value(), 100.0);
    QCOMPARE(total->text(), QStringLiteral("95.00"));
    QCOMPARE(table->item(0, 8)->text(), QStringLiteral("95.00"));

    // 切到没有成绩的学生：四项清零；录入保存后切回自动回填。
    studentCombo->setCurrentIndex(studentCombo->findData(QStringLiteral("20260002")));
    QCOMPARE(studentCombo->currentText(), QStringLiteral("20260002 李四"));
    for (QDoubleSpinBox *spin : {usual, lab, midterm, finalExam}) {
        QCOMPARE(spin->value(), 0.0);
    }
    QCOMPARE(total->text(), QStringLiteral("0.00"));
    QVERIFY(!remove->isEnabled());

    usual->setValue(70.0);
    lab->setValue(60.0);
    midterm->setValue(55.0);
    finalExam->setValue(65.0);
    QCOMPARE(total->text(), QStringLiteral("64.50"));
    save->click();
    QCOMPARE(int(store.scores().size()), 2);
    QCOMPARE(table->rowCount(), 2);

    studentCombo->setCurrentIndex(studentCombo->findData(QStringLiteral("20260001")));
    QCOMPARE(usual->value(), 90.0);
    QCOMPARE(lab->value(), 90.0);
    QCOMPARE(midterm->value(), 90.0);
    QCOMPARE(finalExam->value(), 100.0);
    QCOMPARE(total->text(), QStringLiteral("95.00"));
    QVERIFY(remove->isEnabled());

    // 删除当前成绩：确认后删除并刷新。
    const ClickOutcome deleteOutcome =
        clickButtonWithDialogs(page, QStringLiteral("scoreDeleteButton"), QMessageBox::Yes);
    QCOMPARE(deleteOutcome.messages.size(), 1);
    QVERIFY2(deleteOutcome.titles.first().contains(QStringLiteral("确认删除")),
             qPrintable(deleteOutcome.titles.first()));
    QVERIFY2(deleteOutcome.messages.first().contains(QStringLiteral("20260001 张三")),
             qPrintable(deleteOutcome.messages.first()));
    QVERIFY2(deleteOutcome.messages.first().contains(QStringLiteral("C001 C++程序设计")),
             qPrintable(deleteOutcome.messages.first()));
    QVERIFY(store.findScore(QStringLiteral("20260001"), QStringLiteral("C001")) == nullptr);
    QCOMPARE(int(store.scores().size()), 1);
    QCOMPARE(table->rowCount(), 1);
    QCOMPARE(usual->value(), 0.0);
    QCOMPARE(total->text(), QStringLiteral("0.00"));
    QVERIFY(!remove->isEnabled());
    QVERIFY(feedback->text().contains(QStringLiteral("已删除")));

    // 范围限制确保越界值无法进入 DataStore。
    usual->setValue(150.0);
    QCOMPARE(usual->value(), 100.0);
    usual->setValue(-20.0);
    QCOMPARE(usual->value(), 0.0);

    // 保存失败时显示 DataStore 返回的错误。
    studentCombo->addItem(QStringLiteral("99999999 不存在"), QStringLiteral("99999999"));
    studentCombo->setCurrentIndex(studentCombo->count() - 1);
    usual->setValue(60.0);
    const ClickOutcome failOutcome =
        clickButtonWithDialogs(page, QStringLiteral("scoreSaveButton"), QMessageBox::Ok);
    QCOMPARE(failOutcome.messages.size(), 1);
    QCOMPARE(failOutcome.titles.first(), QStringLiteral("保存失败"));
    QVERIFY(failOutcome.messages.first().contains(QStringLiteral("未找到学号")));
    QCOMPARE(int(store.scores().size()), 1);
}

void ScorePageTest::legacyEmptyAndMissingBaseDataStates()
{
    {
        DataStore store;
        ScorePage page(&store, teacherSession());
        page.show();
        QTest::qWait(20);
        auto *studentCombo = page.findChild<QComboBox *>(QStringLiteral("scoreStudentCombo"));
        auto *courseCombo = page.findChild<QComboBox *>(QStringLiteral("scoreCourseCombo"));
        auto *hint = page.findChild<QLabel *>(QStringLiteral("scoreHintLabel"));
        auto *total = page.findChild<QLabel *>(QStringLiteral("scoreTotalLabel"));
        auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
        auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
        auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
        QVERIFY(studentCombo && courseCombo && hint && total && save && remove && table);
        QCOMPARE(studentCombo->count(), 0);
        QCOMPARE(courseCombo->count(), 0);
        QVERIFY(!save->isEnabled());
        QVERIFY(!remove->isEnabled());
        QVERIFY(!hint->isHidden());
        QCOMPARE(hint->text(), QStringLiteral("请先录入学生和课程"));
        QCOMPARE(total->text(), QStringLiteral("—"));
        QCOMPARE(table->rowCount(), 0);
    }
    {
        DataStore store;
        QVERIFY(store.addStudent(makeStudent(QStringLiteral("20260001"), QStringLiteral("张三"))));
        ScorePage page(&store, teacherSession());
        page.show();
        QTest::qWait(20);
        auto *hint = page.findChild<QLabel *>(QStringLiteral("scoreHintLabel"));
        auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
        auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
        auto *total = page.findChild<QLabel *>(QStringLiteral("scoreTotalLabel"));
        QVERIFY(hint && save && remove && total);
        QCOMPARE(hint->text(), QStringLiteral("请先录入课程"));
        QVERIFY(!save->isEnabled());
        QVERIFY(!remove->isEnabled());
        QCOMPARE(total->text(), QStringLiteral("—"));
    }
    {
        DataStore store;
        QVERIFY(store.addCourse(makeCourse(QStringLiteral("C001"), QStringLiteral("C++程序设计"),
                                           20.0, 20.0, 20.0, 40.0)));
        ScorePage page(&store, teacherSession());
        page.show();
        QTest::qWait(20);
        auto *hint = page.findChild<QLabel *>(QStringLiteral("scoreHintLabel"));
        auto *save = page.findChild<QPushButton *>(QStringLiteral("scoreSaveButton"));
        auto *remove = page.findChild<QPushButton *>(QStringLiteral("scoreDeleteButton"));
        auto *total = page.findChild<QLabel *>(QStringLiteral("scoreTotalLabel"));
        QVERIFY(hint && save && remove && total);
        QCOMPARE(hint->text(), QStringLiteral("请先录入学生"));
        QVERIFY(!save->isEnabled());
        QVERIFY(!remove->isEnabled());
        QCOMPARE(total->text(), QStringLiteral("—"));
    }
}

void ScorePageTest::legacyTableLayoutAndSelectionRemainIntact()
{
    DataStore store;
    QVERIFY(buildBaseStore(store));
    QVERIFY(addExistingScore(store, QStringLiteral("20260001"), QStringLiteral("C001"),
                             80.0, 85.0, 70.0, 90.0));
    QVERIFY(addExistingScore(store, QStringLiteral("20260002"), QStringLiteral("C002"),
                             70.0, 60.0, 55.0, 65.0));

    ScorePage page(&store, adminSession());
    page.show();
    QTest::qWait(80);

    auto *table = page.findChild<QTableWidget *>(QStringLiteral("scoreTable"));
    QVERIFY(table);
    QCOMPARE(table->columnCount(), 9);
    const QStringList headers = defaultHeaders();
    for (int column = 0; column < headers.size(); ++column) {
        QCOMPARE(table->horizontalHeaderItem(column)->text(), headers.at(column));
        QVERIFY(!(table->item(0, column)->flags() & Qt::ItemIsEditable));
    }
    QCOMPARE(table->editTriggers(), QAbstractItemView::NoEditTriggers);
    QHeaderView *header = table->horizontalHeader();
    QCOMPARE(header->sectionResizeMode(0), QHeaderView::Interactive);
    QVERIFY(header->stretchLastSection());

    // 默认列宽按内容适配，前 8 列不截断内容（末列自动拉伸）。
    const QFontMetrics headerMetrics(header->font());
    const QFontMetrics cellMetrics(table->font());
    for (int column = 0; column < 8; ++column) {
        int needed = qMax(header->sectionSizeHint(column),
                          headerMetrics.horizontalAdvance(
                              table->horizontalHeaderItem(column)->text()));
        for (int row = 0; row < table->rowCount(); ++row) {
            if (const QTableWidgetItem *item = table->item(row, column)) {
                needed = qMax(needed,
                              cellMetrics.horizontalAdvance(item->text()));
            }
        }
        QVERIFY2(table->columnWidth(column) >= needed,
                 qPrintable(QStringLiteral("列 %1 宽度 %2 小于内容所需 %3")
                                .arg(column)
                                .arg(table->columnWidth(column))
                                .arg(needed)));
    }

    // 再次单击已选中的行应取消选择（原有交互）。
    const QTableWidgetItem *item = table->item(0, 1);
    QVERIFY(item);
    const QPoint point = table->visualItemRect(item).center();
    table->clearSelection();
    QTest::qWait(10);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTest::qWait(20);
    QVERIFY2(!table->selectionModel()->selectedRows().isEmpty(),
             "第一次点击没有选中行");
    QTest::qWait(QApplication::doubleClickInterval() + 50);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
    QTest::qWait(20);
    QVERIFY2(table->selectionModel()->selectedRows().isEmpty(),
             "再次点击已选行后没有取消选择");
}

QTEST_MAIN(ScorePageTest)
#include "tst_scorepage.moc"
