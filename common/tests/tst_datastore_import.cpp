#include <QtTest>

#include "datastore.h"

#include <QSignalSpy>

namespace {

Student student(const QString &id,
                const QString &name,
                const QString &className = QStringLiteral("计科2401"),
                const QString &major = QStringLiteral("计算机科学与技术"))
{
    Student value;
    value.id = id;
    value.name = name;
    value.className = className;
    value.major = major;
    return value;
}

Course course(const QString &id,
              const QString &name,
              double credit = 2.0,
              double usual = 20.0,
              double lab = 20.0,
              double midterm = 20.0,
              double finalExam = 40.0)
{
    Course value;
    value.id = id;
    value.name = name;
    value.credit = credit;
    value.usualWeight = usual;
    value.labWeight = lab;
    value.midtermWeight = midterm;
    value.finalWeight = finalExam;
    return value;
}

ScoreRecord score(const QString &studentId,
                  const QString &courseId,
                  double usual,
                  double lab,
                  double midterm,
                  double finalExam)
{
    ScoreRecord value;
    value.studentId = studentId;
    value.courseId = courseId;
    value.usual = usual;
    value.lab = lab;
    value.midterm = midterm;
    value.finalExam = finalExam;
    return value;
}

bool seedBase(DataStore &store)
{
    return store.addStudent(student(QStringLiteral("S1"), QStringLiteral("张三")))
        && store.addStudent(student(QStringLiteral("S2"), QStringLiteral("李四"),
                                    QStringLiteral("软工2401"),
                                    QStringLiteral("软件工程")))
        && store.addCourse(course(QStringLiteral("C1"), QStringLiteral("高等数学")))
        && store.addCourse(course(QStringLiteral("C2"), QStringLiteral("大学英语")));
}

} // namespace

class DataStoreImportTest : public QObject
{
    Q_OBJECT

private slots:
    void studentImportUpsertsCountsAndSignalsOnce();
    void studentImportRejectsInvalidOrDuplicateWithoutPartialChange();
    void courseImportUpsertsRecalculatesTotalsAndSignalsOnce();
    void courseImportRejectsInvalidOrDuplicateWithoutPartialChange();
    void scoreImportUpsertsCountsAndSignalsOnce();
    void scoreImportRejectsInvalidOrDuplicateWithoutPartialChange();
};

void DataStoreImportTest::studentImportUpsertsCountsAndSignalsOnce()
{
    DataStore store;
    QVERIFY(seedBase(store));
    QSignalSpy changed(&store, &DataStore::changed);

    const std::vector<Student> rows{
        student(QStringLiteral(" S1 "), QStringLiteral(" 张三改 "),
                QStringLiteral(" 计科2402 "), QStringLiteral(" 软件工程 ")),
        student(QStringLiteral("S3"), QStringLiteral("王五")),
        student(QStringLiteral("S4"), QStringLiteral("赵六"))};
    int inserted = -1;
    int updated = -1;
    int errorIndex = -1;
    QString error = QStringLiteral("stale");

    QVERIFY(store.importStudents(rows, &inserted, &updated,
                                 &errorIndex, &error));
    QCOMPARE(inserted, 2);
    QCOMPARE(updated, 1);
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.isEmpty());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(store.students().size(), std::size_t(4));
    QCOMPARE(store.findStudent(QStringLiteral("S1"))->name,
             QStringLiteral("张三改"));
    QCOMPARE(store.findStudent(QStringLiteral("S1"))->className,
             QStringLiteral("计科2402"));
    QCOMPARE(store.findStudent(QStringLiteral("S1"))->major,
             QStringLiteral("软件工程"));
    QCOMPARE(store.findStudent(QStringLiteral("S2"))->name,
             QStringLiteral("李四"));
    QCOMPARE(store.students().at(2).id, QStringLiteral("S3"));
    QCOMPARE(store.students().at(3).id, QStringLiteral("S4"));

    // 所有输出参数都可省略，nullptr 不应崩溃。
    QVERIFY(store.importStudents({student(QStringLiteral("S5"),
                                          QStringLiteral("钱七"))}));
    QCOMPARE(changed.count(), 2);
    QCOMPARE(store.students().size(), std::size_t(5));
}

void DataStoreImportTest::studentImportRejectsInvalidOrDuplicateWithoutPartialChange()
{
    DataStore store;
    QVERIFY(seedBase(store));
    const std::size_t before = store.students().size();
    QSignalSpy changed(&store, &DataStore::changed);
    int inserted = 99;
    int updated = 99;
    int errorIndex = 99;
    QString error;

    // 第二条记录缺姓名：不能先改第一条，也不能新增 S3。
    QVERIFY(!store.importStudents(
        {student(QStringLiteral("S3"), QStringLiteral("王五")),
         student(QStringLiteral("S4"), QString())},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("姓名不能为空")));
    QCOMPARE(inserted, 0);
    QCOMPARE(updated, 0);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.students().size(), before);
    QVERIFY(!store.findStudent(QStringLiteral("S3")));

    errorIndex = 99;
    QVERIFY(!store.importStudents(
        {student(QStringLiteral("S1"), QStringLiteral("张三改")),
         student(QStringLiteral("S1"), QStringLiteral("重复学号"))},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("学号重复")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.findStudent(QStringLiteral("S1"))->name,
             QStringLiteral("张三"));

    // 空批次：失败，errorIndex 为 -1。
    QVERIFY(!store.importStudents({}, &inserted, &updated,
                                  &errorIndex, &error));
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.contains(QStringLiteral("没有可导入")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.students().size(), before);
}

void DataStoreImportTest::courseImportUpsertsRecalculatesTotalsAndSignalsOnce()
{
    DataStore store;
    QVERIFY(seedBase(store));
    QVERIFY(store.setScore(score(QStringLiteral("S1"), QStringLiteral("C1"),
                                 80.0, 0.0, 0.0, 90.0)));
    QCOMPARE(store.totalScore(*store.findScore(QStringLiteral("S1"),
                                                QStringLiteral("C1"))),
             52.0); // 原权重：平时 20%、实验 20%、期中 20%、期末 40%
    QSignalSpy changed(&store, &DataStore::changed);

    Course changedCourse = course(QStringLiteral(" C1 "),
                                  QStringLiteral(" 高等数学（上） "),
                                  4.0, 0.0, 0.0, 0.0, 100.0);
    const Course newCourse = course(QStringLiteral("C3"), QStringLiteral("程序设计"),
                                    3.0, 10.0, 20.0, 20.0, 50.0);
    int inserted = -1;
    int updated = -1;
    int errorIndex = -1;
    QString error = QStringLiteral("stale");

    QVERIFY(store.importCourses({changedCourse, newCourse},
                                &inserted, &updated, &errorIndex, &error));
    QCOMPARE(inserted, 1);
    QCOMPARE(updated, 1);
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.isEmpty());
    QCOMPARE(changed.count(), 1);
    const Course *saved = store.findCourse(QStringLiteral("C1"));
    QVERIFY(saved);
    QCOMPARE(saved->name, QStringLiteral("高等数学（上）"));
    QCOMPARE(saved->credit, 4.0);
    QCOMPARE(saved->finalWeight, 100.0);
    QCOMPARE(store.totalScore(*store.findScore(QStringLiteral("S1"),
                                                QStringLiteral("C1"))),
             90.0);
    QVERIFY(store.findCourse(QStringLiteral("C3")));
    QCOMPARE(store.courses().size(), std::size_t(3));
}

void DataStoreImportTest::courseImportRejectsInvalidOrDuplicateWithoutPartialChange()
{
    DataStore store;
    QVERIFY(seedBase(store));
    const std::size_t before = store.courses().size();
    const Course original = *store.findCourse(QStringLiteral("C1"));
    QSignalSpy changed(&store, &DataStore::changed);
    int inserted = 99;
    int updated = 99;
    int errorIndex = 99;
    QString error;

    // 第二条记录权重合计 90：整批失败，不新增 C3、不修改 C1。
    QVERIFY(!store.importCourses(
        {course(QStringLiteral("C1"), QStringLiteral("修改失败")),
         course(QStringLiteral("C3"), QStringLiteral("无效课程"),
                2.0, 20.0, 20.0, 20.0, 30.0)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("权重之和必须为 100")));
    QCOMPARE(inserted, 0);
    QCOMPARE(updated, 0);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.courses().size(), before);
    QCOMPARE(store.findCourse(QStringLiteral("C1"))->name, original.name);
    QVERIFY(!store.findCourse(QStringLiteral("C3")));

    errorIndex = 99;
    QVERIFY(!store.importCourses(
        {course(QStringLiteral("C4"), QStringLiteral("课程四")),
         course(QStringLiteral("C4"), QStringLiteral("重复课程号"))},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("课程号重复")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.courses().size(), before);

    // 数值非法：学分 <= 0。
    errorIndex = 99;
    QVERIFY(!store.importCourses(
        {course(QStringLiteral("C5"), QStringLiteral("无效学分"), 0.0)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 0);
    QVERIFY(error.contains(QStringLiteral("学分必须大于 0")));
    QCOMPARE(store.courses().size(), before);
    QCOMPARE(changed.count(), 0);

    QVERIFY(!store.importCourses({}, &inserted, &updated,
                                 &errorIndex, &error));
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.contains(QStringLiteral("没有可导入")));
}

void DataStoreImportTest::scoreImportUpsertsCountsAndSignalsOnce()
{
    DataStore store;
    QVERIFY(seedBase(store));
    QVERIFY(store.setScore(score(QStringLiteral("S1"), QStringLiteral("C1"),
                                 70.0, 70.0, 70.0, 70.0)));
    QSignalSpy changed(&store, &DataStore::changed);

    int inserted = -1;
    int updated = -1;
    int errorIndex = -1;
    QString error = QStringLiteral("stale");
    QVERIFY(store.importScores(
        {score(QStringLiteral(" S1 "), QStringLiteral(" C1 "),
               80.0, 90.0, 85.0, 95.0),
         score(QStringLiteral("S2"), QStringLiteral("C2"),
               60.0, 0.0, 50.0, 40.0)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(inserted, 1);
    QCOMPARE(updated, 1);
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.isEmpty());
    QCOMPARE(changed.count(), 1);
    QCOMPARE(store.scores().size(), std::size_t(2));
    const ScoreRecord *updatedScore = store.findScore(QStringLiteral("S1"),
                                                       QStringLiteral("C1"));
    QVERIFY(updatedScore);
    QCOMPARE(updatedScore->usual, 80.0);
    QCOMPARE(updatedScore->lab, 90.0);
    QCOMPARE(updatedScore->midterm, 85.0);
    QCOMPARE(updatedScore->finalExam, 95.0);
    QVERIFY(store.findScore(QStringLiteral("S2"), QStringLiteral("C2")));
}

void DataStoreImportTest::scoreImportRejectsInvalidOrDuplicateWithoutPartialChange()
{
    DataStore store;
    QVERIFY(seedBase(store));
    QVERIFY(store.setScore(score(QStringLiteral("S1"), QStringLiteral("C1"),
                                 70.0, 70.0, 70.0, 70.0)));
    const ScoreRecord *original = store.findScore(QStringLiteral("S1"),
                                                  QStringLiteral("C1"));
    QVERIFY(original);
    const double originalUsual = original->usual;
    QSignalSpy changed(&store, &DataStore::changed);
    int inserted = 99;
    int updated = 99;
    int errorIndex = 99;
    QString error;

    // 未知学号：第一条合法记录也不能写入，已有记录不能更新。
    QVERIFY(!store.importScores(
        {score(QStringLiteral("S1"), QStringLiteral("C1"),
               10.0, 10.0, 10.0, 10.0),
         score(QStringLiteral("S_UNKNOWN"), QStringLiteral("C2"),
               60.0, 60.0, 60.0, 60.0)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("未找到学号")));
    QCOMPARE(inserted, 0);
    QCOMPARE(updated, 0);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.scores().size(), std::size_t(1));
    QCOMPARE(store.findScore(QStringLiteral("S1"), QStringLiteral("C1"))->usual,
             originalUsual);

    // 分数越界。
    errorIndex = 99;
    QVERIFY(!store.importScores(
        {score(QStringLiteral("S1"), QStringLiteral("C2"),
               60.0, 60.0, 60.0, 100.01)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 0);
    QVERIFY(error.contains(QStringLiteral("0–100")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.scores().size(), std::size_t(1));

    // 文件内重复的 学号+课程号。
    errorIndex = 99;
    QVERIFY(!store.importScores(
        {score(QStringLiteral("S1"), QStringLiteral("C2"),
               60.0, 60.0, 60.0, 60.0),
         score(QStringLiteral("S1"), QStringLiteral("C2"),
               50.0, 50.0, 50.0, 50.0)},
        &inserted, &updated, &errorIndex, &error));
    QCOMPARE(errorIndex, 1);
    QVERIFY(error.contains(QStringLiteral("成绩记录重复")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.scores().size(), std::size_t(1));

    QVERIFY(!store.importScores({}, &inserted, &updated,
                                &errorIndex, &error));
    QCOMPARE(errorIndex, -1);
    QVERIFY(error.contains(QStringLiteral("没有可导入")));
    QCOMPARE(changed.count(), 0);
    QCOMPARE(store.scores().size(), std::size_t(1));
}

QTEST_APPLESS_MAIN(DataStoreImportTest)

#include "tst_datastore_import.moc"
