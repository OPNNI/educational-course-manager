#include "coursemodel.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace {
constexpr qint64 MaxFileBytes = 4 * 1024 * 1024;

bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}

bool textValid(const QString &text, int limit, bool optional = false)
{
    return (optional || !text.isEmpty()) && text == text.trimmed()
        && text.size() <= limit && !text.contains(QChar::Null);
}

QString key(const QString &value) { return value.simplified().toCaseFolded(); }

bool number(const QJsonValue &value, int *result)
{
    if (!value.isDouble()) return false;
    const double n = value.toDouble();
    if (!std::isfinite(n) || n < 0 || n > 1000000000 || std::floor(n) != n) return false;
    *result = int(n);
    return true;
}

bool fields(const QJsonObject &object, const QStringList &names)
{
    if (object.size() != names.size()) return false;
    for (const QString &name : names) if (!object.contains(name)) return false;
    return true;
}

template<class T> int indexOf(const QList<T> &items, int id)
{
    for (int i = 0; i < items.size(); ++i) if (items[i].id == id) return i;
    return -1;
}
}

QString CourseModel::passwordHash(const QString &salt, const QString &password)
{
    return QString::fromLatin1(QCryptographicHash::hash((salt + ":" + password).toUtf8(),
                                                        QCryptographicHash::Sha256).toHex());
}

CourseModel::State CourseModel::demonstration()
{
    State state;
    const QStringList names = {QStringLiteral("Анна Сергеевна Волкова"), QStringLiteral("Михаил Олегович Орлов"),
        QStringLiteral("Алексей Иванов"), QStringLiteral("Мария Смирнова"), QStringLiteral("Дмитрий Кузнецов")};
    for (int i = 0; i < names.size(); ++i) {
        Account account;
        account.user = {state.nextId++, (i < 2 ? "teacher" + QString::number(i + 1)
                                              : "student" + QString::number(i - 1)), names[i],
                        i < 2 ? Role::Teacher : Role::Student};
        account.salt = QUuid::createUuid().toString(QUuid::WithoutBraces).remove('-');
        account.hash = passwordHash(account.salt, i < 2 ? "teacher123" : "student123");
        state.accounts.append(account);
    }
    state.courses = {{6, 1, QStringLiteral("Основы программирования"), QStringLiteral("Переменные, условия, циклы и функции.")},
                     {7, 1, QStringLiteral("Базы данных"), QStringLiteral("Таблицы, связи и простые запросы.")},
                     {8, 2, QStringLiteral("Компьютерные сети"), QStringLiteral("Устройство локальных сетей.")}};
    state.plan = {{9, 6, QStringLiteral("Переменные и типы данных"), 4, QStringLiteral("Практическая работа")},
                  {10, 6, QStringLiteral("Условия и циклы"), 6, QStringLiteral("Тест")},
                  {11, 7, QStringLiteral("Реляционная модель"), 4, QStringLiteral("Тест")},
                  {12, 7, QStringLiteral("Запросы SELECT"), 6, QStringLiteral("Практическая работа")},
                  {13, 8, QStringLiteral("Сетевые устройства"), 4, QStringLiteral("Опрос")},
                  {14, 8, QStringLiteral("Адресация IPv4"), 4, QStringLiteral("Тест")}};
    state.enrollments = {{6, {3, 4}}, {7, {3, 5}}, {8, {4, 5}}};
    const QDate today = QDate::currentDate();
    state.lessons = {{15, 6, today.addDays(1), QTime(9, 0), 90, "201", QStringLiteral("Переменные и типы данных")},
                     {16, 7, today.addDays(2), QTime(11, 0), 90, "204", QStringLiteral("Реляционная модель")},
                     {17, 8, today.addDays(1), QTime(11, 0), 90, "305", QStringLiteral("Сетевые устройства")}};
    state.grades = {{18, 6, 3, QStringLiteral("Практическая работа 1"), 5, today},
                    {19, 6, 4, QStringLiteral("Практическая работа 1"), 4, today},
                    {20, 7, 3, QStringLiteral("Входной тест"), 4, today},
                    {21, 8, 5, QStringLiteral("Опрос"), 5, today}};
    state.nextId = 22;
    return state;
}

bool CourseModel::validate(const State &state, QString *error)
{
    const auto invalid = [error](const QString &detail) { return fail(error, QStringLiteral("Ошибка данных: ") + detail); };
    if (state.accounts.isEmpty() || state.accounts.size() > 100 || state.courses.size() > 100
        || state.plan.size() > 1000 || state.lessons.size() > 500 || state.grades.size() > 5000)
        return invalid(QStringLiteral("превышен допустимый размер списка."));
    QSet<int> ids;
    const auto acceptId = [&ids](int id) { if (id <= 0 || id >= 1000000000 || ids.contains(id)) return false;
                                          ids.insert(id); return true; };
    QMap<int, User> users;
    QSet<QString> logins;
    const QRegularExpression loginPattern("^[a-z][a-z0-9_]{2,31}$");
    const QRegularExpression saltPattern("^[0-9a-f]{32}$"), hashPattern("^[0-9a-f]{64}$");
    for (const Account &account : state.accounts) {
        const User &user = account.user;
        if (!acceptId(user.id) || !textValid(user.name, 100) || !loginPattern.match(user.login).hasMatch()
            || logins.contains(user.login) || !saltPattern.match(account.salt).hasMatch()
            || !hashPattern.match(account.hash).hasMatch()
            || (user.role != Role::Teacher && user.role != Role::Student))
            return invalid(QStringLiteral("некорректная учётная запись."));
        logins.insert(user.login); users.insert(user.id, user);
    }
    QMap<int, Course> courses;
    QSet<QString> titles;
    for (const Course &course : state.courses) {
        const QString titleKey = QString::number(course.teacherId) + ":" + key(course.title);
        if (!acceptId(course.id) || !users.contains(course.teacherId) || users[course.teacherId].role != Role::Teacher
            || !textValid(course.title, 120) || !textValid(course.description, 1000, true) || titles.contains(titleKey))
            return invalid(QStringLiteral("название курса пустое, слишком длинное или уже используется; проверьте преподавателя."));
        titles.insert(titleKey); courses.insert(course.id, course);
    }
    for (auto it = state.enrollments.cbegin(); it != state.enrollments.cend(); ++it) {
        if (!courses.contains(it.key())) return invalid(QStringLiteral("участники ссылаются на отсутствующий курс."));
        for (int id : it.value())
            if (!users.contains(id) || users[id].role != Role::Student)
                return invalid(QStringLiteral("участник курса должен быть студентом."));
    }
    titles.clear();
    for (const PlanItem &item : state.plan) {
        const QString titleKey = QString::number(item.courseId) + ":" + key(item.title);
        if (!acceptId(item.id) || !courses.contains(item.courseId) || !textValid(item.title, 120)
            || item.hours < 1 || item.hours > 200 || !textValid(item.control, 80) || titles.contains(titleKey))
            return invalid(QStringLiteral("тема должна быть уникальной в курсе; часы от 1 до 200, вид контроля обязателен."));
        titles.insert(titleKey);
    }
    for (const Lesson &lesson : state.lessons) {
        if (!acceptId(lesson.id) || !courses.contains(lesson.courseId) || !lesson.date.isValid()
            || lesson.date.year() < 2000 || lesson.date.year() > 2100 || !lesson.time.isValid()
            || lesson.time.second() != 0 || lesson.time.msec() != 0 || lesson.duration < 15 || lesson.duration > 240
            || lesson.time.hour() * 60 + lesson.time.minute() + lesson.duration > 24 * 60
            || !textValid(lesson.room, 40) || !textValid(lesson.topic, 120))
            return invalid(QStringLiteral("занятие: дата 2000–2100, длительность 15–240 минут, окончание не позже полуночи; аудитория и тема обязательны."));
    }
    // Полуоткрытые интервалы позволяют начинать следующее занятие в момент окончания предыдущего.
    for (int i = 0; i < state.lessons.size(); ++i) {
        const Lesson &a = state.lessons[i];
        const int aStart = a.time.hour() * 60 + a.time.minute();
        for (int j = i + 1; j < state.lessons.size(); ++j) {
            const Lesson &b = state.lessons[j];
            const int bStart = b.time.hour() * 60 + b.time.minute();
            if (a.date != b.date || aStart >= bStart + b.duration || bStart >= aStart + a.duration) continue;
            if (courses[a.courseId].teacherId == courses[b.courseId].teacherId)
                return invalid(QStringLiteral("пересечение занятий преподавателя."));
            if (key(a.room) == key(b.room)) return invalid(QStringLiteral("аудитория уже занята в это время."));
            QSet<int> common = state.enrollments.value(a.courseId);
            common.intersect(state.enrollments.value(b.courseId));
            if (!common.isEmpty()) return invalid(QStringLiteral("пересечение занятий студента."));
        }
    }
    for (const Grade &grade : state.grades)
        if (!acceptId(grade.id) || !courses.contains(grade.courseId) || !users.contains(grade.studentId)
            || !state.enrollments.value(grade.courseId).contains(grade.studentId) || !textValid(grade.title, 120)
            || grade.value < 2 || grade.value > 5 || !grade.date.isValid()
            || grade.date.year() < 2000 || grade.date.year() > 2100)
            return invalid(QStringLiteral("оценка от 2 до 5 доступна только участнику курса; название работы обязательно."));
    if (state.nextId <= 0 || state.nextId > 1000000000) return invalid(QStringLiteral("некорректный счётчик идентификаторов."));
    for (int id : ids) if (id >= state.nextId) return invalid(QStringLiteral("счётчик идентификаторов устарел."));
    return true;
}

bool CourseModel::write(const QString &path, const State &state, QString *error)
{
    QJsonArray accounts, courses, plan, lessons, grades, enrollments;
    for (const Account &a : state.accounts)
        accounts.append(QJsonObject{{"id", a.user.id}, {"login", a.user.login}, {"name", a.user.name},
            {"role", a.user.role == Role::Teacher ? "teacher" : "student"}, {"salt", a.salt}, {"hash", a.hash}});
    for (const Course &c : state.courses)
        courses.append(QJsonObject{{"id", c.id}, {"teacherId", c.teacherId}, {"title", c.title}, {"description", c.description}});
    for (const PlanItem &p : state.plan)
        plan.append(QJsonObject{{"id", p.id}, {"courseId", p.courseId}, {"title", p.title}, {"hours", p.hours}, {"control", p.control}});
    for (const Lesson &l : state.lessons)
        lessons.append(QJsonObject{{"id", l.id}, {"courseId", l.courseId}, {"date", l.date.toString(Qt::ISODate)},
            {"time", l.time.toString("HH:mm")}, {"duration", l.duration}, {"room", l.room}, {"topic", l.topic}});
    for (const Grade &g : state.grades)
        grades.append(QJsonObject{{"id", g.id}, {"courseId", g.courseId}, {"studentId", g.studentId},
            {"title", g.title}, {"value", g.value}, {"date", g.date.toString(Qt::ISODate)}});
    for (auto it = state.enrollments.cbegin(); it != state.enrollments.cend(); ++it) {
        QList<int> students = it.value().values();
        std::sort(students.begin(), students.end());
        for (int id : students) enrollments.append(QJsonObject{{"courseId", it.key()}, {"studentId", id}});
    }
    const QByteArray data = QJsonDocument(QJsonObject{{"version", 1}, {"nextId", state.nextId}, {"accounts", accounts},
        {"courses", courses}, {"plan", plan}, {"lessons", lessons}, {"grades", grades}, {"enrollments", enrollments}}).toJson();
    if (data.size() > MaxFileBytes) return fail(error, QStringLiteral("Файл данных превысит 4 МБ. Изменение не сохранено."));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        return fail(error, QStringLiteral("Не удалось сохранить данные: ") + file.errorString());
    return true;
}

bool CourseModel::read(const QString &path, State *state, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error, QStringLiteral("Не удалось открыть данные: ") + file.errorString());
    if (file.size() > MaxFileBytes) return fail(error, QStringLiteral("Файл данных превышает 4 МБ."));
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    const auto invalid = [error]() { return fail(error, QStringLiteral("Некорректный формат файла данных. Исходный файл не изменён.")); };
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) return invalid();
    const QJsonObject root = document.object();
    if (!fields(root, {"version", "nextId", "accounts", "courses", "plan", "lessons", "grades", "enrollments"})
        || !root["version"].isDouble() || root["version"].toDouble() != 1) return invalid();
    State loaded;
    if (!number(root["nextId"], &loaded.nextId)) return invalid();
    const QMap<QString, int> limits = {{"accounts", 100}, {"courses", 100}, {"plan", 1000},
                                      {"lessons", 500}, {"grades", 5000}, {"enrollments", 10000}};
    for (auto it = limits.cbegin(); it != limits.cend(); ++it)
        if (!root[it.key()].isArray() || root[it.key()].toArray().size() > it.value()) return invalid();
    for (const QJsonValue &value : root["accounts"].toArray()) {
        const QJsonObject o = value.toObject(); Account a;
        if (!fields(o, {"id", "login", "name", "role", "salt", "hash"}) || !number(o["id"], &a.user.id)
            || !o["login"].isString() || !o["name"].isString() || !o["salt"].isString() || !o["hash"].isString()
            || (o["role"] != "teacher" && o["role"] != "student")) return invalid();
        a.user.login = o["login"].toString(); a.user.name = o["name"].toString();
        a.user.role = o["role"] == "teacher" ? Role::Teacher : Role::Student;
        a.salt = o["salt"].toString(); a.hash = o["hash"].toString(); loaded.accounts.append(a);
    }
    for (const QJsonValue &value : root["courses"].toArray()) {
        const QJsonObject o = value.toObject(); Course c;
        if (!fields(o, {"id", "teacherId", "title", "description"}) || !number(o["id"], &c.id)
            || !number(o["teacherId"], &c.teacherId) || !o["title"].isString() || !o["description"].isString()) return invalid();
        c.title = o["title"].toString(); c.description = o["description"].toString(); loaded.courses.append(c);
    }
    for (const QJsonValue &value : root["plan"].toArray()) {
        const QJsonObject o = value.toObject(); PlanItem p;
        if (!fields(o, {"id", "courseId", "title", "hours", "control"}) || !number(o["id"], &p.id)
            || !number(o["courseId"], &p.courseId) || !number(o["hours"], &p.hours)
            || !o["title"].isString() || !o["control"].isString()) return invalid();
        p.title = o["title"].toString(); p.control = o["control"].toString(); loaded.plan.append(p);
    }
    for (const QJsonValue &value : root["lessons"].toArray()) {
        const QJsonObject o = value.toObject(); Lesson l;
        if (!fields(o, {"id", "courseId", "date", "time", "duration", "room", "topic"}) || !number(o["id"], &l.id)
            || !number(o["courseId"], &l.courseId) || !number(o["duration"], &l.duration)
            || !o["date"].isString() || !o["time"].isString() || !o["room"].isString() || !o["topic"].isString()) return invalid();
        l.date = QDate::fromString(o["date"].toString(), Qt::ISODate); l.time = QTime::fromString(o["time"].toString(), "HH:mm");
        if (l.date.toString(Qt::ISODate) != o["date"].toString() || l.time.toString("HH:mm") != o["time"].toString()) return invalid();
        l.room = o["room"].toString(); l.topic = o["topic"].toString(); loaded.lessons.append(l);
    }
    for (const QJsonValue &value : root["grades"].toArray()) {
        const QJsonObject o = value.toObject(); Grade g;
        if (!fields(o, {"id", "courseId", "studentId", "title", "value", "date"}) || !number(o["id"], &g.id)
            || !number(o["courseId"], &g.courseId) || !number(o["studentId"], &g.studentId) || !number(o["value"], &g.value)
            || !o["title"].isString() || !o["date"].isString()) return invalid();
        g.date = QDate::fromString(o["date"].toString(), Qt::ISODate);
        if (g.date.toString(Qt::ISODate) != o["date"].toString()) return invalid();
        g.title = o["title"].toString(); loaded.grades.append(g);
    }
    for (const QJsonValue &value : root["enrollments"].toArray()) {
        const QJsonObject o = value.toObject(); int course = 0, student = 0;
        if (!fields(o, {"courseId", "studentId"}) || !number(o["courseId"], &course) || !number(o["studentId"], &student)
            || loaded.enrollments[course].contains(student)) return invalid();
        loaded.enrollments[course].insert(student);
    }
    if (!validate(loaded, error)) return false;
    *state = loaded;
    return true;
}

bool CourseModel::open(const QString &path, QString *error)
{
    State loaded;
    if (path.trimmed().isEmpty()) return fail(error, QStringLiteral("Не задан путь к файлу данных."));
    if (QFileInfo::exists(path)) { if (!read(path, &loaded, error)) return false; }
    else { loaded = demonstration(); if (!validate(loaded, error) || !write(path, loaded, error)) return false; }
    m_state = loaded; m_path = path; m_userId = 0; m_ready = true;
    return true;
}

bool CourseModel::login(const QString &login, const QString &password, QString *error)
{
    logout();
    if (!m_ready) return fail(error, QStringLiteral("Данные не загружены."));
    for (const Account &a : m_state.accounts)
        if (a.user.login == login.trimmed() && a.hash == passwordHash(a.salt, password)) { m_userId = a.user.id; return true; }
    return fail(error, QStringLiteral("Неверный логин или пароль."));
}

void CourseModel::logout() { m_userId = 0; }

User CourseModel::currentUser() const
{
    for (const Account &a : m_state.accounts) if (a.user.id == m_userId) return a.user;
    return {};
}

bool CourseModel::canView(int courseId) const
{
    if (!isLoggedIn()) return false;
    const int i = indexOf(m_state.courses, courseId);
    return i >= 0 && (m_state.courses[i].teacherId == m_userId || m_state.enrollments.value(courseId).contains(m_userId));
}

QString CourseModel::userName(int userId) const
{
    if (!isLoggedIn()) return {};
    for (const Account &a : m_state.accounts) {
        if (a.user.id != userId) continue;
        if (userId == m_userId || (currentUser().role == Role::Teacher && a.user.role == Role::Student)) return a.user.name;
        for (const Course &c : courses()) if (c.teacherId == userId) return a.user.name;
    }
    return {};
}

QList<Course> CourseModel::courses() const
{
    QList<Course> result;
    for (const Course &c : m_state.courses) if (canView(c.id)) result.append(c);
    return result;
}

QList<PlanItem> CourseModel::planItems(int courseId) const
{
    QList<PlanItem> result;
    if (canView(courseId)) for (const PlanItem &p : m_state.plan) if (p.courseId == courseId) result.append(p);
    return result;
}

QList<Lesson> CourseModel::lessons(int courseId) const
{
    QList<Lesson> result;
    for (const Lesson &l : m_state.lessons) if ((!courseId || l.courseId == courseId) && canView(l.courseId)) result.append(l);
    std::sort(result.begin(), result.end(), [](const Lesson &a, const Lesson &b) {
        return a.date != b.date ? a.date < b.date : (a.time != b.time ? a.time < b.time : a.id < b.id);
    });
    return result;
}

QList<Grade> CourseModel::grades(int courseId) const
{
    QList<Grade> result;
    for (const Grade &g : m_state.grades)
        if ((!courseId || g.courseId == courseId) && canView(g.courseId)
            && (currentUser().role == Role::Teacher || g.studentId == m_userId)) result.append(g);
    return result;
}

QList<User> CourseModel::students(int courseId) const
{
    QList<User> result;
    if (!canView(courseId)) return result;
    for (const Account &a : m_state.accounts)
        if (m_state.enrollments.value(courseId).contains(a.user.id)
            && (currentUser().role == Role::Teacher || a.user.id == m_userId)) result.append(a.user);
    return result;
}

double CourseModel::averageGrade(int courseId) const
{
    const QList<Grade> visible = grades(courseId);
    if (visible.isEmpty()) return 0;
    int sum = 0;
    for (const Grade &grade : visible) sum += grade.value;
    return double(sum) / visible.size();
}

QList<User> CourseModel::availableStudents(int courseId) const
{
    QList<User> result;
    if (!requireOwner(courseId, nullptr)) return result;
    for (const Account &a : m_state.accounts)
        if (a.user.role == Role::Student && !m_state.enrollments.value(courseId).contains(a.user.id)) result.append(a.user);
    return result;
}

bool CourseModel::requireTeacher(QString *error) const
{
    return (isLoggedIn() && currentUser().role == Role::Teacher) || fail(error, QStringLiteral("Действие доступно только преподавателю."));
}

bool CourseModel::requireOwner(int courseId, QString *error) const
{
    if (!requireTeacher(error)) return false;
    const int i = indexOf(m_state.courses, courseId);
    return (i >= 0 && m_state.courses[i].teacherId == m_userId) || fail(error, QStringLiteral("Курс не найден или принадлежит другому преподавателю."));
}

bool CourseModel::commit(const State &state, QString *error)
{
    if (!m_ready) return fail(error, QStringLiteral("Данные не загружены."));
    // Память меняется только после успешной проверки и атомарной записи файла.
    if (!validate(state, error) || !write(m_path, state, error)) return false;
    m_state = state;
    return true;
}

bool CourseModel::addCourse(const QString &title, const QString &description, QString *error)
{
    if (!requireTeacher(error)) return false;
    State next = m_state;
    next.courses.append({next.nextId++, m_userId, title.trimmed(), description.trimmed()});
    return commit(next, error);
}

bool CourseModel::editCourse(int id, const QString &title, const QString &description, QString *error)
{
    if (!requireOwner(id, error)) return false;
    State next = m_state; Course &c = next.courses[indexOf(next.courses, id)];
    c.title = title.trimmed(); c.description = description.trimmed();
    return commit(next, error);
}

bool CourseModel::removeCourse(int id, QString *error)
{
    if (!requireOwner(id, error)) return false;
    State next = m_state; next.courses.removeAt(indexOf(next.courses, id)); next.enrollments.remove(id);
    for (int i = next.plan.size() - 1; i >= 0; --i) if (next.plan[i].courseId == id) next.plan.removeAt(i);
    for (int i = next.lessons.size() - 1; i >= 0; --i) if (next.lessons[i].courseId == id) next.lessons.removeAt(i);
    for (int i = next.grades.size() - 1; i >= 0; --i) if (next.grades[i].courseId == id) next.grades.removeAt(i);
    return commit(next, error);
}

bool CourseModel::addPlanItem(int courseId, const QString &title, int hours, const QString &control, QString *error)
{
    if (!requireOwner(courseId, error)) return false;
    State next = m_state; next.plan.append({next.nextId++, courseId, title.trimmed(), hours, control.trimmed()});
    return commit(next, error);
}

bool CourseModel::editPlanItem(int id, const QString &title, int hours, const QString &control, QString *error)
{
    const int i = indexOf(m_state.plan, id);
    if (i < 0) return fail(error, QStringLiteral("Тема не найдена."));
    if (!requireOwner(m_state.plan[i].courseId, error)) return false;
    State next = m_state; next.plan[i].title = title.trimmed(); next.plan[i].hours = hours; next.plan[i].control = control.trimmed();
    return commit(next, error);
}

bool CourseModel::removePlanItem(int id, QString *error)
{
    const int i = indexOf(m_state.plan, id);
    if (i < 0) return fail(error, QStringLiteral("Тема не найдена."));
    if (!requireOwner(m_state.plan[i].courseId, error)) return false;
    State next = m_state; next.plan.removeAt(i);
    return commit(next, error);
}

bool CourseModel::enrollStudent(int courseId, int studentId, QString *error)
{
    if (!requireOwner(courseId, error)) return false;
    if (m_state.enrollments.value(courseId).contains(studentId)) return fail(error, QStringLiteral("Студент уже записан на курс."));
    State next = m_state; next.enrollments[courseId].insert(studentId);
    return commit(next, error);
}

bool CourseModel::removeStudent(int courseId, int studentId, QString *error)
{
    if (!requireOwner(courseId, error)) return false;
    if (!m_state.enrollments.value(courseId).contains(studentId)) return fail(error, QStringLiteral("Студент не записан на курс."));
    State next = m_state; next.enrollments[courseId].remove(studentId);
    for (int i = next.grades.size() - 1; i >= 0; --i)
        if (next.grades[i].courseId == courseId && next.grades[i].studentId == studentId) next.grades.removeAt(i);
    return commit(next, error);
}

bool CourseModel::addLesson(int courseId, const QDate &date, const QTime &time, int duration,
                          const QString &room, const QString &topic, QString *error)
{
    if (!requireOwner(courseId, error)) return false;
    State next = m_state; next.lessons.append({next.nextId++, courseId, date, time, duration, room.trimmed(), topic.trimmed()});
    return commit(next, error);
}

bool CourseModel::editLesson(int id, const QDate &date, const QTime &time, int duration,
                           const QString &room, const QString &topic, QString *error)
{
    const int i = indexOf(m_state.lessons, id);
    if (i < 0) return fail(error, QStringLiteral("Занятие не найдено."));
    if (!requireOwner(m_state.lessons[i].courseId, error)) return false;
    State next = m_state; next.lessons[i] = {id, next.lessons[i].courseId, date, time, duration, room.trimmed(), topic.trimmed()};
    return commit(next, error);
}

bool CourseModel::removeLesson(int id, QString *error)
{
    const int i = indexOf(m_state.lessons, id);
    if (i < 0) return fail(error, QStringLiteral("Занятие не найдено."));
    if (!requireOwner(m_state.lessons[i].courseId, error)) return false;
    State next = m_state; next.lessons.removeAt(i);
    return commit(next, error);
}

bool CourseModel::addGrade(int courseId, int studentId, const QString &title, int value, QString *error)
{
    if (!requireOwner(courseId, error)) return false;
    State next = m_state; next.grades.append({next.nextId++, courseId, studentId, title.trimmed(), value, QDate::currentDate()});
    return commit(next, error);
}

bool CourseModel::editGrade(int id, const QString &title, int value, QString *error)
{
    const int i = indexOf(m_state.grades, id);
    if (i < 0) return fail(error, QStringLiteral("Оценка не найдена."));
    if (!requireOwner(m_state.grades[i].courseId, error)) return false;
    State next = m_state; next.grades[i].title = title.trimmed(); next.grades[i].value = value;
    return commit(next, error);
}

bool CourseModel::removeGrade(int id, QString *error)
{
    const int i = indexOf(m_state.grades, id);
    if (i < 0) return fail(error, QStringLiteral("Оценка не найдена."));
    if (!requireOwner(m_state.grades[i].courseId, error)) return false;
    State next = m_state; next.grades.removeAt(i);
    return commit(next, error);
}
