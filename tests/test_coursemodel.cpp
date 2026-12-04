#include <QtTest>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopedPointer>
#include <QTemporaryDir>
#include "coursemodel.h"

class CourseModelTest : public QObject {
    Q_OBJECT
private:
    QScopedPointer<QTemporaryDir> directory;
    CourseModel model;
    QString path;
    QString error;

    QByteArray bytes(const QString &filePath) {
        QFile file(filePath); if (!file.open(QIODevice::ReadOnly)) return {};
        return file.readAll();
    }
    bool save(const QString &filePath, const QByteArray &data) {
        QFile file(filePath); return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    }
    QJsonObject root() { return QJsonDocument::fromJson(bytes(path)).object(); }
    void setFirst(QJsonObject &root, const QString &list, const QString &field, const QJsonValue &value) {
        QJsonArray array = root[list].toArray(); QJsonObject object = array[0].toObject();
        object[field] = value; array[0] = object; root[list] = array;
    }

private slots:
    void init() {
        directory.reset(new QTemporaryDir);
        QVERIFY(directory->isValid());
        path = directory->filePath("courses.json");
        model = CourseModel(); error.clear();
        QVERIFY2(model.open(path, &error), qPrintable(error));
        QVERIFY(model.login("teacher1", "teacher123", &error));
    }

    void authenticationAndVisibility() {
        QCOMPARE(model.currentUser().id, 1);
        QCOMPARE(model.courses().size(), 2);
        QCOMPARE(model.lessons().size(), 2);
        QCOMPARE(model.grades().size(), 3);
        QVERIFY(model.planItems(8).isEmpty());
        QVERIFY(model.students(8).isEmpty());
        QVERIFY(model.availableStudents(8).isEmpty());
        QVERIFY(model.userName(2).isEmpty());
        QVERIFY(!model.userName(5).isEmpty());
        QVERIFY(!model.login("teacher1", "wrong", &error));
        QVERIFY(!model.isLoggedIn());
        QCOMPARE(model.currentUser().id, 0);
        QVERIFY(model.courses().isEmpty());
        QVERIFY(model.lessons().isEmpty());
        QVERIFY(model.grades().isEmpty());
        QVERIFY(model.userName(1).isEmpty());
        QVERIFY(!model.login("missing", "teacher123"));
        QVERIFY(model.login(" student2 ", "student123"));
        QCOMPARE(model.currentUser().id, 4);
        QCOMPARE(model.courses().size(), 2);
        QCOMPARE(model.grades().size(), 1);
        QCOMPARE(model.grades().first().studentId, 4);
        QCOMPARE(model.students(6).size(), 1);
        QCOMPARE(model.students(6).first().id, 4);
        QVERIFY(model.availableStudents(6).isEmpty());
        QVERIFY(model.userName(3).isEmpty());
        QVERIFY(!model.userName(1).isEmpty());
        QVERIFY(!model.userName(4).isEmpty());
        model.logout();
        QVERIFY(model.planItems(6).isEmpty());
        CourseModel unopened;
        QVERIFY(!unopened.login("teacher1", "teacher123", &error));
        QVERIFY(!unopened.isReady());
    }

    void roleChecks_data() {
        QTest::addColumn<QString>("login");
        QTest::addColumn<QString>("password");
        QTest::newRow("student") << "student1" << "student123";
        QTest::newRow("other-teacher") << "teacher2" << "teacher123";
        QTest::newRow("anonymous") << "" << "";
    }
    void roleChecks() {
        QFETCH(QString, login); QFETCH(QString, password);
        model.logout();
        if (!login.isEmpty()) QVERIFY(model.login(login, password));
        const QByteArray before = bytes(path);
        QVERIFY(!model.editCourse(6, "Forbidden", "", &error));
        QVERIFY(!model.removeCourse(6, &error));
        QVERIFY(!model.addPlanItem(6, "Forbidden", 2, "Test", &error));
        QVERIFY(!model.editPlanItem(9, "Forbidden", 2, "Test", &error));
        QVERIFY(!model.removePlanItem(9, &error));
        QVERIFY(!model.enrollStudent(6, 5, &error));
        QVERIFY(!model.removeStudent(6, 3, &error));
        QVERIFY(!model.addLesson(6, QDate(2030, 1, 1), QTime(9, 0), 60, "1", "Forbidden", &error));
        QVERIFY(!model.editLesson(15, QDate(2030, 1, 1), QTime(9, 0), 60, "1", "Forbidden", &error));
        QVERIFY(!model.removeLesson(15, &error));
        QVERIFY(!model.addGrade(6, 3, "Forbidden", 5, &error));
        QVERIFY(!model.editGrade(18, "Forbidden", 5, &error));
        QVERIFY(!model.removeGrade(18, &error));
        if (login != "teacher2") QVERIFY(!model.addCourse("Forbidden", "", &error));
        QCOMPARE(bytes(path), before);
    }

    void coursesAndCascade() {
        QVERIFY(!model.addCourse(" ", "", &error));
        QVERIFY(!model.addCourse(QString(121, 'x'), "", &error));
        QVERIFY(!model.addCourse("Good", QString(1001, 'x'), &error));
        QVERIFY(model.addCourse("  New course  ", " Description ", &error));
        const int id = model.courses().last().id;
        QCOMPARE(model.courses().last().title, QString("New course"));
        QVERIFY(!model.addCourse("NEW   COURSE", "", &error));
        QVERIFY(model.editCourse(id, "Updated", "", &error));
        QCOMPARE(model.courses().last().title, QString("Updated"));
        QVERIFY(!model.editCourse(999, "Unknown", "", &error));
        QVERIFY(!model.removeCourse(999, &error));
        QVERIFY(model.addPlanItem(id, "Topic", 2, "Test", &error));
        QVERIFY(model.enrollStudent(id, 5, &error));
        QVERIFY(model.addLesson(id, QDate(2030, 1, 1), QTime(12, 0), 60, "5", "Topic", &error));
        QVERIFY(model.addGrade(id, 5, "Work", 4, &error));
        QVERIFY(model.removeCourse(id, &error));
        QVERIFY(model.planItems(id).isEmpty()); QVERIFY(model.lessons(id).isEmpty());
        QVERIFY(model.grades(id).isEmpty()); QVERIFY(model.students(id).isEmpty());
        CourseModel reloaded;
        QVERIFY2(reloaded.open(path, &error), qPrintable(error));
        QVERIFY(reloaded.login("teacher1", "teacher123"));
        QCOMPARE(reloaded.courses().size(), 2);
    }

    void planValidationAndCrud() {
        QVERIFY(!model.addPlanItem(6, "", 2, "Test", &error));
        QVERIFY(!model.addPlanItem(6, "Topic", 0, "Test", &error));
        QVERIFY(!model.addPlanItem(6, "Topic", 201, "Test", &error));
        QVERIFY(!model.addPlanItem(6, "Topic", 2, "", &error));
        QVERIFY(model.addPlanItem(6, " Topic ", 200, " Exam ", &error));
        const int id = model.planItems(6).last().id;
        QVERIFY(!model.addPlanItem(6, "TOPIC", 1, "Test", &error));
        QVERIFY(model.editPlanItem(id, "Changed", 1, "None", &error));
        QCOMPARE(model.planItems(6).last().hours, 1);
        QCOMPARE(model.planItems(6).last().title, QString("Changed"));
        QVERIFY(model.removePlanItem(id, &error));
        QCOMPARE(model.planItems(6).size(), 2);
        QVERIFY(!model.editPlanItem(id, "No", 1, "No", &error));
        QVERIFY(!model.removePlanItem(id, &error));
    }

    void lessonsValidation_data() {
        QTest::addColumn<QDate>("date"); QTest::addColumn<QTime>("time");
        QTest::addColumn<int>("duration"); QTest::addColumn<QString>("room");
        QTest::addColumn<QString>("topic");
        QTest::newRow("invalid-date") << QDate() << QTime(12,0) << 60 << "1" << "Topic";
        QTest::newRow("early-date") << QDate(1999,1,1) << QTime(12,0) << 60 << "1" << "Topic";
        QTest::newRow("late-date") << QDate(2101,1,1) << QTime(12,0) << 60 << "1" << "Topic";
        QTest::newRow("invalid-time") << QDate(2030,1,1) << QTime() << 60 << "1" << "Topic";
        QTest::newRow("seconds") << QDate(2030,1,1) << QTime(12,0,1) << 60 << "1" << "Topic";
        QTest::newRow("milliseconds") << QDate(2030,1,1) << QTime(12,0,0,1) << 60 << "1" << "Topic";
        QTest::newRow("too-short") << QDate(2030,1,1) << QTime(12,0) << 14 << "1" << "Topic";
        QTest::newRow("too-long") << QDate(2030,1,1) << QTime(12,0) << 241 << "1" << "Topic";
        QTest::newRow("midnight-crossing") << QDate(2030,1,1) << QTime(23,30) << 60 << "1" << "Topic";
        QTest::newRow("empty-room") << QDate(2030,1,1) << QTime(12,0) << 60 << " " << "Topic";
        QTest::newRow("empty-topic") << QDate(2030,1,1) << QTime(12,0) << 60 << "1" << " ";
    }
    void lessonsValidation() {
        QFETCH(QDate,date); QFETCH(QTime,time); QFETCH(int,duration); QFETCH(QString,room); QFETCH(QString,topic);
        const QByteArray before = bytes(path);
        QVERIFY(!model.addLesson(6, date, time, duration, room, topic, &error));
        QCOMPARE(model.lessons().size(), 2);
        QCOMPARE(bytes(path), before);
    }

    void scheduleConflictsAndCrud() {
        const QDate day(2030,1,1);
        QVERIFY(model.addLesson(6, day, QTime(9,0), 60, " Lab A ", "One", &error));
        const int firstId = model.lessons(6).last().id;
        QVERIFY(!model.addLesson(7, day, QTime(9,30), 60, "Other", "Teacher conflict", &error));
        QVERIFY(error.contains(QStringLiteral("преподавателя")));
        QVERIFY(model.login("teacher2", "teacher123"));
        QVERIFY(!model.addLesson(8, day, QTime(9,30), 60, "lab   a", "Room conflict", &error));
        QVERIFY(error.contains(QStringLiteral("аудитория")));
        QVERIFY(!model.addLesson(8, day, QTime(9,30), 60, "Other", "Student conflict", &error));
        QVERIFY(error.contains(QStringLiteral("студента")));
        QVERIFY(model.addLesson(8, day, QTime(10,0), 60, "Lab A", "Adjacent", &error));
        const int secondId = model.lessons(8).last().id;
        QVERIFY(!model.editLesson(secondId, day, QTime(9,59), 60, "Other", "Overlap one minute", &error));
        QCOMPARE(model.lessons(8).last().time, QTime(10,0));
        QVERIFY(model.editLesson(secondId, day.addDays(1), QTime(9,0), 60, "Lab A", "Other day", &error));
        QVERIFY(model.removeLesson(secondId, &error));
        QVERIFY(!model.removeLesson(secondId, &error));
        QVERIFY(!model.editLesson(secondId, day, QTime(12,0), 60, "1", "No", &error));
        QVERIFY(model.login("teacher1", "teacher123"));
        QVERIFY(model.editLesson(firstId, day, QTime(23,0), 60, "1", "Ends at midnight", &error));
        QVERIFY(model.addLesson(7, day, QTime(0,0), 15, "1", "Starts at midnight", &error));
        QVERIFY(model.lessons().first().date <= model.lessons().last().date);
    }

    void enrollmentConflictAndCascade() {
        const QDate day(2031,1,1);
        QVERIFY(model.addCourse("Teacher one", "", &error));
        const int first = model.courses().last().id;
        QVERIFY(model.enrollStudent(first, 3, &error));
        QVERIFY(!model.enrollStudent(first, 3, &error));
        QVERIFY(!model.enrollStudent(first, 1, &error));
        QVERIFY(!model.enrollStudent(first, 999, &error));
        QCOMPARE(model.availableStudents(first).size(), 2);
        QVERIFY(model.addLesson(first, day, QTime(12,0), 60, "101", "Topic", &error));
        QVERIFY(model.login("teacher2", "teacher123"));
        QVERIFY(model.addCourse("Teacher two", "", &error));
        const int second = model.courses().last().id;
        QVERIFY(model.addLesson(second, day, QTime(12,30), 60, "102", "Topic", &error));
        QVERIFY(!model.enrollStudent(second, 3, &error));
        QVERIFY(model.students(second).isEmpty());
        QVERIFY(model.enrollStudent(second, 4, &error));
        QVERIFY(model.addGrade(second, 4, "Work", 5, &error));
        QVERIFY(model.removeStudent(second, 4, &error));
        QVERIFY(model.grades(second).isEmpty());
        QVERIFY(!model.removeStudent(second, 4, &error));
        QVERIFY(model.login("teacher1", "teacher123"));
        QVERIFY(model.removeStudent(first, 3, &error));
        QVERIFY(model.login("teacher2", "teacher123"));
        QVERIFY(model.enrollStudent(second, 3, &error));
        CourseModel copy; QVERIFY(copy.open(path, &error));
    }

    void gradesAndAverage() {
        QCOMPARE(model.averageGrade(6), 4.5);
        QCOMPARE(model.averageGrade(8), 0.0);
        QVERIFY(!model.addGrade(6, 3, "Bad", 1, &error));
        QVERIFY(!model.addGrade(6, 3, "Bad", 6, &error));
        QVERIFY(!model.addGrade(6, 5, "Not enrolled", 5, &error));
        QVERIFY(!model.addGrade(6, 3, " ", 5, &error));
        QVERIFY(model.addGrade(6, 3, " Work ", 2, &error));
        const int id = model.grades(6).last().id;
        const QDate date = model.grades(6).last().date;
        QVERIFY(model.editGrade(id, "Revised", 3, &error));
        QCOMPARE(model.grades(6).last().value, 3);
        QCOMPARE(model.grades(6).last().date, date);
        QCOMPARE(model.averageGrade(6), 4.0);
        QVERIFY(model.login("student1", "student123"));
        QCOMPARE(model.grades(6).size(), 2);
        QCOMPARE(model.averageGrade(6), 4.0);
        QVERIFY(model.login("student2", "student123"));
        QCOMPARE(model.grades(6).size(), 1);
        QCOMPARE(model.averageGrade(6), 4.0);
        QVERIFY(model.login("teacher1", "teacher123"));
        QVERIFY(model.removeGrade(id, &error));
        QVERIFY(!model.removeGrade(id, &error));
        QVERIFY(!model.editGrade(id, "No", 5, &error));
        QCOMPARE(model.averageGrade(6), 4.5);
    }

    void persistenceAndPasswords() {
        QVERIFY(model.editCourse(6, QStringLiteral("Русское название"), QStringLiteral("Описание"), &error));
        CourseModel loaded; QVERIFY2(loaded.open(path, &error), qPrintable(error));
        QVERIFY(!loaded.isLoggedIn());
        QCOMPARE(loaded.storagePath(), path);
        QVERIFY(loaded.login("teacher1", "teacher123"));
        QCOMPARE(loaded.courses().first().title, QStringLiteral("Русское название"));
        QCOMPARE(loaded.planItems(6).size(), 2);
        QCOMPARE(loaded.students(6).size(), 2);
        QCOMPARE(loaded.lessons().size(), 2);
        QCOMPARE(loaded.grades(6).size(), 2);
        QVERIFY(!bytes(path).contains("teacher123"));
        QVERIFY(!bytes(path).contains("student123"));
        const QJsonArray accounts = root()["accounts"].toArray();
        QCOMPARE(accounts[0].toObject()["salt"].toString().size(), 32);
        QCOMPARE(accounts[0].toObject()["hash"].toString().size(), 64);
        QVERIFY(accounts[0].toObject()["salt"] != accounts[1].toObject()["salt"]);
        QVERIFY(accounts[0].toObject()["hash"] != accounts[1].toObject()["hash"]);
    }

    void saveFailureRollback() {
        const QByteArray before = bytes(path);
        QVERIFY(QFile::rename(path, path + ".backup"));
        QVERIFY(QDir().mkdir(path));
        QVERIFY(!model.addCourse("Will fail", "", &error));
        QCOMPARE(model.courses().size(), 2);
        QVERIFY(!model.editGrade(18, "Will fail", 2, &error));
        QCOMPARE(model.grades(6).first().value, 5);
        QVERIFY(!model.removeStudent(6, 3, &error));
        QCOMPARE(model.students(6).size(), 2);
        QCOMPARE(bytes(path + ".backup"), before);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".backup", path));
        QVERIFY(model.addCourse("Works again", "", &error));
        QCOMPARE(model.courses().last().id, 22);
    }

    void corruptFiles_data() {
        QTest::addColumn<QString>("caseName");
        const QStringList cases = {"version", "unknown-key", "array-type", "account-limit", "empty-accounts", "account-type",
            "duplicate-login", "bad-login", "bad-name", "bad-salt", "bad-hash", "bad-role", "duplicate-id", "fractional-id",
            "negative-id", "string-id", "next-id", "next-id-type", "course-title", "course-description", "course-owner",
            "missing-course-field", "plan-course", "plan-hours", "plan-type", "plan-duplicate", "lesson-course", "lesson-date",
            "lesson-time", "lesson-duration", "lesson-room", "lesson-conflict", "grade-student", "grade-course", "grade-value",
            "grade-date", "grade-title", "enrollment-course", "enrollment-student", "duplicate-enrollment", "enrollment-type"};
        for (const QString &name : cases) QTest::newRow(qPrintable(name)) << name;
    }
    void corruptFiles() {
        QFETCH(QString, caseName);
        QJsonObject data = root();
        if (caseName == "version") data["version"] = 2;
        else if (caseName == "unknown-key") data["surprise"] = true;
        else if (caseName == "array-type") data["courses"] = "invalid";
        else if (caseName == "account-limit") { QJsonArray a; for (int i=0;i<101;++i) a.append(1); data["accounts"]=a; }
        else if (caseName == "empty-accounts") data["accounts"] = QJsonArray();
        else if (caseName == "account-type") data["accounts"] = QJsonArray{1};
        else if (caseName == "duplicate-login") setFirst(data,"accounts","login","teacher2");
        else if (caseName == "bad-login") setFirst(data,"accounts","login","Bad Login");
        else if (caseName == "bad-name") setFirst(data,"accounts","name","");
        else if (caseName == "bad-salt") setFirst(data,"accounts","salt","not-hex");
        else if (caseName == "bad-hash") setFirst(data,"accounts","hash","not-hex");
        else if (caseName == "bad-role") setFirst(data,"accounts","role","admin");
        else if (caseName == "duplicate-id") setFirst(data,"courses","id",1);
        else if (caseName == "fractional-id") setFirst(data,"courses","id",6.5);
        else if (caseName == "negative-id") setFirst(data,"courses","id",-1);
        else if (caseName == "string-id") setFirst(data,"courses","id","6");
        else if (caseName == "next-id") data["nextId"] = 6;
        else if (caseName == "next-id-type") data["nextId"] = false;
        else if (caseName == "course-title") setFirst(data,"courses","title","");
        else if (caseName == "course-description") setFirst(data,"courses","description",12);
        else if (caseName == "course-owner") setFirst(data,"courses","teacherId",3);
        else if (caseName == "missing-course-field") { QJsonArray a=data["courses"].toArray(); auto o=a[0].toObject(); o.remove("title"); a[0]=o;data["courses"]=a; }
        else if (caseName == "plan-course") setFirst(data,"plan","courseId",999);
        else if (caseName == "plan-hours") setFirst(data,"plan","hours",0);
        else if (caseName == "plan-type") setFirst(data,"plan","control",true);
        else if (caseName == "plan-duplicate") { QJsonArray a=data["plan"].toArray(); auto o=a[0].toObject(); o["id"]=22;a.append(o);data["plan"]=a;data["nextId"]=23; }
        else if (caseName == "lesson-course") setFirst(data,"lessons","courseId",999);
        else if (caseName == "lesson-date") setFirst(data,"lessons","date","2030-02-30");
        else if (caseName == "lesson-time") setFirst(data,"lessons","time","9:00");
        else if (caseName == "lesson-duration") setFirst(data,"lessons","duration",300);
        else if (caseName == "lesson-room") setFirst(data,"lessons","room",false);
        else if (caseName == "lesson-conflict") { QJsonArray a=data["lessons"].toArray();auto o=a[0].toObject();o["id"]=22;a.append(o);data["lessons"]=a;data["nextId"]=23; }
        else if (caseName == "grade-student") setFirst(data,"grades","studentId",5);
        else if (caseName == "grade-course") setFirst(data,"grades","courseId",999);
        else if (caseName == "grade-value") setFirst(data,"grades","value",6);
        else if (caseName == "grade-date") setFirst(data,"grades","date","29.11.2026");
        else if (caseName == "grade-title") setFirst(data,"grades","title",false);
        else if (caseName == "enrollment-course") setFirst(data,"enrollments","courseId",999);
        else if (caseName == "enrollment-student") setFirst(data,"enrollments","studentId",1);
        else if (caseName == "duplicate-enrollment") { QJsonArray a=data["enrollments"].toArray();a.append(a[0]);data["enrollments"]=a; }
        else if (caseName == "enrollment-type") setFirst(data,"enrollments","studentId",true);
        const QString damaged = directory->filePath("damaged.json");
        const QByteArray damagedBytes = QJsonDocument(data).toJson();
        QVERIFY(save(damaged, damagedBytes));
        QVERIFY2(!model.open(damaged, &error), qPrintable(caseName));
        QVERIFY(!error.isEmpty());
        QCOMPARE(model.currentUser().id, 1);
        QCOMPARE(model.courses().size(), 2);
        QCOMPARE(model.storagePath(), path);
        QCOMPARE(bytes(damaged), damagedBytes);
        CourseModel fresh;
        QVERIFY(!fresh.open(damaged, &error));
        QVERIFY(!fresh.isReady());
    }

    void malformedAndMissingFiles() {
        const QString bad = directory->filePath("bad.json");
        for (const QByteArray &data : {QByteArray("{"), QByteArray("[]"), QByteArray("null"), QByteArray(4*1024*1024+1, ' ')}) {
            QVERIFY(save(bad,data));
            QVERIFY(!model.open(bad,&error));
            QCOMPARE(model.currentUser().id,1);
            QCOMPARE(bytes(bad),data);
        }
        QVERIFY(!model.open("", &error));
        QVERIFY(!model.open(directory->filePath("missing/fail.json"), &error));
        QVERIFY(!model.open(directory->path(), &error));
        QCOMPARE(model.courses().size(),2);
    }

    void oversizedSaveRollback() {
        QJsonObject data = root();
        QJsonArray courses, plan, lessons, grades, enrollments;
        QJsonArray accounts=data["accounts"].toArray();
        for (int userId=6;userId<=100;++userId) {
            QJsonObject account=accounts[0].toObject();account["id"]=userId;
            account["login"]="student_"+QString::number(userId);account["role"]="student";
            account["name"]=QString(100,QChar(0x4E2D));accounts.append(account);
        }
        data["accounts"]=accounts;
        int id = 101;
        for (int i=0;i<100;++i) courses.append(QJsonObject{{"id",id++},{"teacherId",1},
            {"title",QString(115,QChar(0x4E2D))+QString::number(i)},{"description",QString(1000,QChar(0x4E2D))}});
        for (int i=0;i<1000;++i) plan.append(QJsonObject{{"id",id++},{"courseId",101+i%100},
            {"title",QString(115,QChar(0x4E2D))+QString::number(i)},{"hours",1},{"control",QString(80,QChar(0x4E2D))}});
        for (int i=0;i<500;++i) lessons.append(QJsonObject{{"id",id++},{"courseId",101},
            {"date",QDate(2030,1,1).addDays(i).toString(Qt::ISODate)},{"time","09:00"},{"duration",60},
            {"room",QString(40,QChar(0x4E2D))},{"topic",QString(120,QChar(0x4E2D))}});
        for (int i=0;i<5000;++i) grades.append(QJsonObject{{"id",id++},{"courseId",101},{"studentId",3},
            {"title",QString(120,QChar(0x4E2D))},{"value",5},{"date","2030-01-01"}});
        data["courses"]=courses;data["plan"]=plan;data["lessons"]=lessons;data["grades"]=grades;
        for (int course=101;course<=200;++course) for (int student=3;student<=100;++student)
            enrollments.append(QJsonObject{{"courseId",course},{"studentId",student}});
        data["enrollments"]=enrollments;data["nextId"]=id;
        const QByteArray compact = QJsonDocument(data).toJson(QJsonDocument::Compact);
        QVERIFY(compact.size() <= 4*1024*1024);
        QVERIFY(QJsonDocument(data).toJson().size() > 4*1024*1024);
        const QString largePath=directory->filePath("large.json");
        QVERIFY(save(largePath,compact));
        QVERIFY2(model.open(largePath,&error),qPrintable(error));
        QVERIFY(model.login("teacher1","teacher123"));
        const QString previousTitle=model.courses().first().title;
        QVERIFY(!model.editCourse(101,"Changed",QString(1000,QChar(0x4E2D)),&error));
        QVERIFY(error.contains("4"));
        QCOMPARE(model.courses().first().title,previousTitle);
        QCOMPARE(bytes(largePath),compact);
    }
};

QTEST_GUILESS_MAIN(CourseModelTest)
#include "test_coursemodel.moc"
