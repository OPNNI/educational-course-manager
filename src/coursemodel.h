#ifndef COURSEMODEL_H
#define COURSEMODEL_H

#include <QDate>
#include <QList>
#include <QMap>
#include <QSet>
#include <QString>
#include <QTime>

enum class Role { Teacher, Student };

struct User {
    int id = 0;
    QString login;
    QString name;
    Role role = Role::Student;
};

struct Course {
    int id = 0;
    int teacherId = 0;
    QString title;
    QString description;
};

struct PlanItem {
    int id = 0;
    int courseId = 0;
    QString title;
    int hours = 0;
    QString control;
};

struct Lesson {
    int id = 0;
    int courseId = 0;
    QDate date;
    QTime time;
    int duration = 0;
    QString room;
    QString topic;
};

struct Grade {
    int id = 0;
    int courseId = 0;
    int studentId = 0;
    QString title;
    int value = 0;
    QDate date;
};

class CourseModel {
public:
    // Отсутствующий файл создаётся с учебными учётными записями и примерами.
    bool open(const QString &path, QString *error = nullptr);
    bool login(const QString &login, const QString &password, QString *error = nullptr);
    void logout();
    bool isReady() const { return m_ready; }
    bool isLoggedIn() const { return m_userId != 0; }
    User currentUser() const;
    QString storagePath() const { return m_path; }
    QString userName(int userId) const;

    QList<Course> courses() const;
    QList<PlanItem> planItems(int courseId) const;
    QList<Lesson> lessons(int courseId = 0) const;
    QList<Grade> grades(int courseId = 0) const;
    double averageGrade(int courseId) const;
    QList<User> students(int courseId) const;
    QList<User> availableStudents(int courseId) const;

    bool addCourse(const QString &title, const QString &description, QString *error = nullptr);
    bool editCourse(int id, const QString &title, const QString &description, QString *error = nullptr);
    bool removeCourse(int id, QString *error = nullptr);
    bool addPlanItem(int courseId, const QString &title, int hours, const QString &control, QString *error = nullptr);
    bool editPlanItem(int id, const QString &title, int hours, const QString &control, QString *error = nullptr);
    bool removePlanItem(int id, QString *error = nullptr);
    bool enrollStudent(int courseId, int studentId, QString *error = nullptr);
    // При исключении студента его оценки по этому курсу также удаляются.
    bool removeStudent(int courseId, int studentId, QString *error = nullptr);
    bool addLesson(int courseId, const QDate &date, const QTime &time, int duration,
                   const QString &room, const QString &topic, QString *error = nullptr);
    bool editLesson(int id, const QDate &date, const QTime &time, int duration,
                    const QString &room, const QString &topic, QString *error = nullptr);
    bool removeLesson(int id, QString *error = nullptr);
    bool addGrade(int courseId, int studentId, const QString &title, int value, QString *error = nullptr);
    bool editGrade(int id, const QString &title, int value, QString *error = nullptr);
    bool removeGrade(int id, QString *error = nullptr);

private:
    struct Account { User user; QString salt; QString hash; };
    struct State {
        QList<Account> accounts;
        QList<Course> courses;
        QList<PlanItem> plan;
        QList<Lesson> lessons;
        QList<Grade> grades;
        QMap<int, QSet<int>> enrollments;
        int nextId = 1;
    };
    State m_state;
    QString m_path;
    int m_userId = 0;
    bool m_ready = false;

    static State demonstration();
    static bool validate(const State &state, QString *error);
    static bool read(const QString &path, State *state, QString *error);
    static bool write(const QString &path, const State &state, QString *error);
    static QString passwordHash(const QString &salt, const QString &password);
    bool commit(const State &state, QString *error);
    bool canView(int courseId) const;
    bool requireOwner(int courseId, QString *error) const;
    bool requireTeacher(QString *error) const;
};

#endif
