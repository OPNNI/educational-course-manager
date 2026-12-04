#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QHeaderView>
#include <QLineEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimeEdit>
#include <QTimer>

namespace {
void setupTable(QTableWidget *table, const QStringList &headers)
{
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->setWordWrap(true);
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    QObject::connect(table->horizontalHeader(), &QHeaderView::sectionResized,
        table, &QTableWidget::resizeRowsToContents);
}
void addRow(QTableWidget *table, int id, const QStringList &values)
{
    const int row = table->rowCount();
    table->insertRow(row);
    for (int column = 0; column < values.size(); ++column) {
        auto *item = new QTableWidgetItem(values.at(column));
        item->setData(Qt::UserRole, id);
        table->setItem(row, column, item);
    }
}
void selectRow(QTableWidget *table, int id)
{
    int row = 0;
    for (int i = 0; i < table->rowCount(); ++i)
        if (table->item(i, 0)->data(Qt::UserRole).toInt() == id) row = i;
    if (table->rowCount()) table->selectRow(row);
    table->resizeRowsToContents();
}
QLineEdit *textField(QFormLayout &form, const QString &label, const QString &value, int length = 120)
{
    auto *edit = new QLineEdit(value);
    edit->setMaxLength(length);
    form.addRow(label, edit);
    return edit;
}
QSpinBox *numberField(QFormLayout &form, const QString &label, int low, int high, int value)
{
    auto *spin = new QSpinBox;
    spin->setRange(low, high);
    spin->setValue(value);
    form.addRow(label, spin);
    return spin;
}
void dialogButtons(QDialog &dialog, QFormLayout &form)
{
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form.addRow(buttons);
    dialog.setMinimumWidth(460);
}
}

MainWindow::MainWindow(const QString &path, QWidget *parent)
    : QMainWindow(parent), ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setupTable(ui->coursesTable, {QStringLiteral("Курс"), QStringLiteral("Преподаватель"),
        QStringLiteral("Описание")});
    setupTable(ui->planTable, {QStringLiteral("Тема"), QStringLiteral("Часы"),
        QStringLiteral("Форма контроля")});
    setupTable(ui->lessonsTable, {QStringLiteral("Дата"), QStringLiteral("Начало"),
        QStringLiteral("Минуты"), QStringLiteral("Аудитория"), QStringLiteral("Тема")});
    setupTable(ui->gradesTable, {QStringLiteral("Студент"), QStringLiteral("Работа"),
        QStringLiteral("Оценка"), QStringLiteral("Дата")});
    setupTable(ui->studentsTable, {QStringLiteral("Студент"), QStringLiteral("Логин")});
    connect(ui->loginButton, &QPushButton::clicked, this, &MainWindow::signIn);
    connect(ui->passwordEdit, &QLineEdit::returnPressed, this, &MainWindow::signIn);
    connect(ui->logoutButton, &QPushButton::clicked, this, &MainWindow::signOut);
    connect(ui->courseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
        &MainWindow::refreshDetails);
    connect(ui->coursesTable, &QTableWidget::itemSelectionChanged, this, [this] {
        const int index = ui->courseCombo->findData(selectedId(ui->coursesTable));
        if (index >= 0) ui->courseCombo->setCurrentIndex(index);
        updateActions();
    });
    for (auto *table : {ui->planTable, ui->lessonsTable, ui->gradesTable, ui->studentsTable})
        connect(table, &QTableWidget::itemSelectionChanged, this, &MainWindow::updateActions);
    connect(ui->addCourseButton, &QPushButton::clicked, this, [this] { editCourse(true); });
    connect(ui->editCourseButton, &QPushButton::clicked, this, [this] { editCourse(false); });
    connect(ui->addPlanButton, &QPushButton::clicked, this, [this] { editPlan(true); });
    connect(ui->editPlanButton, &QPushButton::clicked, this, [this] { editPlan(false); });
    connect(ui->addLessonButton, &QPushButton::clicked, this, [this] { editLesson(true); });
    connect(ui->editLessonButton, &QPushButton::clicked, this, [this] { editLesson(false); });
    connect(ui->addGradeButton, &QPushButton::clicked, this, [this] { editGrade(true); });
    connect(ui->editGradeButton, &QPushButton::clicked, this, [this] { editGrade(false); });
    connect(ui->enrollButton, &QPushButton::clicked, this, &MainWindow::enrollStudent);
    connect(ui->removeCourseButton, &QPushButton::clicked, this, [this] { removeSelected("course"); });
    connect(ui->removePlanButton, &QPushButton::clicked, this, [this] { removeSelected("plan"); });
    connect(ui->removeLessonButton, &QPushButton::clicked, this, [this] { removeSelected("lesson"); });
    connect(ui->removeGradeButton, &QPushButton::clicked, this, [this] { removeSelected("grade"); });
    connect(ui->removeStudentButton, &QPushButton::clicked, this, [this] { removeSelected("student"); });
    ui->pages->setCurrentIndex(0);
    QString error;
    if (!model.open(path, &error)) {
        ui->loginButton->setEnabled(false);
        ui->loginHint->setText(error +
            QStringLiteral("\nДанные не изменены. Закройте программу и проверьте файл хранилища."));
    }
    ui->statusbar->showMessage(QStringLiteral("Учебная система. Все изменения сохраняются автоматически."));
}
MainWindow::~MainWindow() { delete ui; }
int MainWindow::courseId() const { return ui->courseCombo->currentData().toInt(); }
bool MainWindow::teacher() const { return model.isLoggedIn() && model.currentUser().role == Role::Teacher; }
int MainWindow::selectedId(QTableWidget *table) const
{
    const auto *item = table->item(table->currentRow(), 0);
    return item ? item->data(Qt::UserRole).toInt() : 0;
}
void MainWindow::signIn()
{
    QString error;
    if (!model.login(ui->loginEdit->text(), ui->passwordEdit->text(), &error)) {
        QMessageBox::warning(this, QStringLiteral("Вход"), error);
        return;
    }
    ui->passwordEdit->clear();
    ui->userLabel->setText(model.currentUser().name + (teacher() ? QStringLiteral(" — преподаватель") :
        QStringLiteral(" — студент")));
    if (teacher() && ui->tabs->indexOf(ui->studentsPage) < 0)
        ui->tabs->addTab(ui->studentsPage, QStringLiteral("Студенты"));
    if (!teacher()) ui->tabs->removeTab(ui->tabs->indexOf(ui->studentsPage));
    ui->tabs->setCurrentIndex(0);
    ui->pages->setCurrentIndex(1);
    refreshCourses();
}
void MainWindow::signOut()
{
    if (!confirm(QStringLiteral("Выйти из учётной записи? Все изменения уже сохранены."))) return;
    model.logout();
    // При смене пользователя очищаются даже невидимые таблицы.
    ui->courseCombo->clear();
    for (auto *table : {ui->coursesTable, ui->planTable, ui->lessonsTable, ui->gradesTable,
        ui->studentsTable})
        table->setRowCount(0);
    ui->summaryLabel->clear();
    ui->userLabel->clear();
    ui->loginEdit->clear();
    ui->passwordEdit->clear();
    ui->pages->setCurrentIndex(0);
    ui->loginEdit->setFocus();
}
void MainWindow::refreshCourses(int preferred)
{
    if (!preferred) preferred = courseId();
    {
        const QSignalBlocker comboBlock(ui->courseCombo), tableBlock(ui->coursesTable);
        ui->courseCombo->clear();
        ui->coursesTable->setRowCount(0);
        for (const Course &course : model.courses()) {
            ui->courseCombo->addItem(course.title, course.id);
            addRow(ui->coursesTable, course.id, {course.title, model.userName(course.teacherId),
                course.description});
        }
        const int index = ui->courseCombo->findData(preferred);
        if (index >= 0) ui->courseCombo->setCurrentIndex(index);
        selectRow(ui->coursesTable, courseId());
    }
    refreshDetails();
}
void MainWindow::refreshDetails()
{
    const int planId = selectedId(ui->planTable), lessonId = selectedId(ui->lessonsTable);
    const int gradeId = selectedId(ui->gradesTable), studentId = selectedId(ui->studentsTable);
    for (auto *table : {ui->planTable, ui->lessonsTable, ui->gradesTable,
        ui->studentsTable}) table->setRowCount(0);
    int hours = 0;
    for (const PlanItem &item : model.planItems(courseId())) {
        addRow(ui->planTable, item.id, {item.title, QString::number(item.hours), item.control});
        hours += item.hours;
    }
    // Нулевой идентификатор в модели означает все видимые записи; пустой выбор их не показывает.
    if (courseId()) {
        for (const Lesson &lesson : model.lessons(courseId()))
            addRow(ui->lessonsTable, lesson.id, {lesson.date.toString("dd.MM.yyyy"),
                lesson.time.toString("HH:mm"),
                QString::number(lesson.duration), lesson.room, lesson.topic});
        for (const Grade &grade : model.grades(courseId()))
            addRow(ui->gradesTable, grade.id, {model.userName(grade.studentId), grade.title,
                QString::number(grade.value), grade.date.toString("dd.MM.yyyy")});
        for (const User &student : model.students(courseId()))
            addRow(ui->studentsTable, student.id, {student.name, student.login});
    }
    selectRow(ui->planTable, planId); selectRow(ui->lessonsTable, lessonId);
    selectRow(ui->gradesTable, gradeId); selectRow(ui->studentsTable, studentId);
    const QSignalBlocker block(ui->coursesTable);
    selectRow(ui->coursesTable, courseId());
    const double average = courseId() ? model.averageGrade(courseId()) : 0;
    ui->summaryLabel->setText(!courseId() ? QStringLiteral("Доступных курсов пока нет.")
        : QStringLiteral("Тем: %1  |  Учебных часов: %2  |  %3: %4")
          .arg(ui->planTable->rowCount()).arg(hours)
          .arg(teacher() ? QStringLiteral("Средний балл курса") : QStringLiteral("Мой средний балл"))
          .arg(average > 0 ? QString::number(average, 'f', 2) : QStringLiteral("нет оценок")));
    updateActions();
}
void MainWindow::updateActions()
{
    const bool editable = teacher(), selected = editable && courseId();
    for (auto *button : {ui->addCourseButton, ui->editCourseButton, ui->removeCourseButton,
         ui->addPlanButton, ui->editPlanButton, ui->removePlanButton, ui->addLessonButton,
         ui->editLessonButton, ui->removeLessonButton, ui->addGradeButton, ui->editGradeButton,
         ui->removeGradeButton, ui->enrollButton, ui->removeStudentButton}) button->setVisible(editable);
    ui->courseCombo->setEnabled(ui->courseCombo->count() > 0);
    ui->addCourseButton->setEnabled(editable);
    ui->editCourseButton->setEnabled(selected); ui->removeCourseButton->setEnabled(selected);
    ui->addPlanButton->setEnabled(selected); ui->addLessonButton->setEnabled(selected);
    ui->editPlanButton->setEnabled(selected && selectedId(ui->planTable));
    ui->removePlanButton->setEnabled(ui->editPlanButton->isEnabled());
    ui->editLessonButton->setEnabled(selected && selectedId(ui->lessonsTable));
    ui->removeLessonButton->setEnabled(ui->editLessonButton->isEnabled());
    ui->addGradeButton->setEnabled(selected && !model.students(courseId()).isEmpty());
    ui->editGradeButton->setEnabled(selected && selectedId(ui->gradesTable));
    ui->removeGradeButton->setEnabled(ui->editGradeButton->isEnabled());
    ui->enrollButton->setEnabled(selected && !model.availableStudents(courseId()).isEmpty());
    ui->removeStudentButton->setEnabled(selected && selectedId(ui->studentsTable));
}
bool MainWindow::confirm(const QString &text)
{
    return QMessageBox::question(this, QStringLiteral("Подтверждение"), text,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}
void MainWindow::finishAction(bool success, const QString &error, int preferred)
{
    if (!success) QMessageBox::warning(this, QStringLiteral("Операция не выполнена"), error);
    else {
        refreshCourses(preferred);
        ui->statusbar->showMessage(QStringLiteral("Изменения сохранены."));
    }
}
void MainWindow::editCourse(bool create)
{
    Course current;
    for (const auto &course : model.courses()) if (course.id == courseId()) current = course;
    QDialog dialog(this);
        dialog.setWindowTitle(create ? QStringLiteral("Новый курс") : QStringLiteral("Изменить курс"));
    QFormLayout form(&dialog);
    auto *title = textField(form, QStringLiteral("Название"), create ? QString() : current.title);
    auto *description = textField(form, QStringLiteral("Описание"),
        create ? QString() : current.description, 1000);
    dialogButtons(dialog, form);
    while (dialog.exec() == QDialog::Accepted) {
        QString error;
        const bool ok = create ? model.addCourse(title->text(), description->text(), &error)
                               : model.editCourse(current.id, title->text(), description->text(), &error);
        int id = current.id;
        if (ok && create) for (const auto &course : model.courses()) id = qMax(id, course.id);
        finishAction(ok, error, id);
        if (ok) return;
    }
}
void MainWindow::editPlan(bool create)
{
    PlanItem current;
    for (const auto &item : model.planItems(courseId())) if (item.id == selectedId(ui->planTable)) current =
        item;
    QDialog dialog(this);
        dialog.setWindowTitle(create ? QStringLiteral("Новая тема") : QStringLiteral("Изменить тему"));
    QFormLayout form(&dialog);
    auto *title = textField(form, QStringLiteral("Тема"), create ? QString() : current.title);
    auto *hours = numberField(form, QStringLiteral("Учебные часы"), 1, 200, create ? 2 : current.hours);
    auto *control = textField(form, QStringLiteral("Форма контроля"),
        create ? QStringLiteral("Практическая работа") : current.control, 80);
    dialogButtons(dialog, form);
    while (dialog.exec() == QDialog::Accepted) {
        QString error;
        const bool ok = create ? model.addPlanItem(courseId(), title->text(), hours->value(),
            control->text(), &error)
            : model.editPlanItem(current.id, title->text(), hours->value(), control->text(), &error);
        finishAction(ok, error); if (ok) return;
    }
}
void MainWindow::editLesson(bool create)
{
    Lesson current;
    for (const auto &item : model.lessons(courseId())) if (item.id == selectedId(ui->lessonsTable)) current
        = item;
    QDialog dialog(this);
        dialog.setWindowTitle(create ? QStringLiteral("Новое занятие") :
        QStringLiteral("Изменить занятие"));
    QFormLayout form(&dialog);
    auto *date = new QDateEdit(create ? QDate::currentDate() : current.date);
    date->setDateRange(QDate(2000, 1, 1), QDate(2100, 12, 31));
    date->setCalendarPopup(true); date->setDisplayFormat("dd.MM.yyyy"); form.addRow(QStringLiteral("Дата"),
        date);
    auto *time = new QTimeEdit(create ? QTime(9, 0) : current.time);
    time->setDisplayFormat("HH:mm"); form.addRow(QStringLiteral("Начало"), time);
    auto *duration = numberField(form, QStringLiteral("Длительность, мин"), 15, 240,
        create ? 90 : current.duration);
    auto *room = textField(form, QStringLiteral("Аудитория"), create ? QString() : current.room, 40);
    auto *topic = textField(form, QStringLiteral("Тема занятия"), create ? QString() : current.topic);
    dialogButtons(dialog, form);
    while (dialog.exec() == QDialog::Accepted) {
        QString error;
        const bool ok = create ? model.addLesson(courseId(), date->date(), time->time(), duration->value(),
            room->text(), topic->text(), &error)
            : model.editLesson(current.id, date->date(), time->time(), duration->value(), room->text(),
                topic->text(), &error);
        finishAction(ok, error); if (ok) return;
    }
}
void MainWindow::editGrade(bool create)
{
    Grade current;
    for (const auto &item : model.grades(courseId())) if (item.id == selectedId(ui->gradesTable)) current =
        item;
    QDialog dialog(this);
        dialog.setWindowTitle(create ? QStringLiteral("Выставить оценку") :
        QStringLiteral("Изменить оценку"));
    QFormLayout form(&dialog);
    auto *student = new QComboBox;
    for (const User &user : model.students(courseId())) student->addItem(user.name, user.id);
    if (!create) student->setCurrentIndex(student->findData(current.studentId));
    student->setEnabled(create); form.addRow(QStringLiteral("Студент"), student);
    auto *title = textField(form, QStringLiteral("Работа"), create ? QString() : current.title);
    auto *value = numberField(form, QStringLiteral("Оценка"), 2, 5, create ? 5 : current.value);
    dialogButtons(dialog, form);
    while (dialog.exec() == QDialog::Accepted) {
        QString error;
        const bool ok = create ? model.addGrade(courseId(), student->currentData().toInt(), title->text(),
            value->value(), &error)
            : model.editGrade(current.id, title->text(), value->value(), &error);
        finishAction(ok, error); if (ok) return;
    }
}
void MainWindow::enrollStudent()
{
    QDialog dialog(this); dialog.setWindowTitle(QStringLiteral("Записать на курс"));
    QFormLayout form(&dialog);
    auto *students = new QComboBox;
    for (const User &student : model.availableStudents(courseId())) students->addItem(student.name,
        student.id);
    form.addRow(QStringLiteral("Студент"), students); dialogButtons(dialog, form);
    while (dialog.exec() == QDialog::Accepted) {
        QString error;
        const bool ok = model.enrollStudent(courseId(), students->currentData().toInt(), &error);
        finishAction(ok, error); if (ok) return;
    }
}
void MainWindow::removeSelected(const QString &kind)
{
    QString message = QStringLiteral("Удалить выбранную запись?");
    if (kind == "course") message =
        QStringLiteral("Удалить курс вместе с учебным планом, занятиями, списком студентов и оценками?");
    if (kind == "student") message =
        QStringLiteral("Отчислить студента с этого курса? Его оценки по курсу также будут удалены.");
    if (!confirm(message)) return;
    QString error; bool ok = false;
    if (kind == "course") ok = model.removeCourse(courseId(), &error);
    if (kind == "plan") ok = model.removePlanItem(selectedId(ui->planTable), &error);
    if (kind == "lesson") ok = model.removeLesson(selectedId(ui->lessonsTable), &error);
    if (kind == "grade") ok = model.removeGrade(selectedId(ui->gradesTable), &error);
    if (kind == "student") ok = model.removeStudent(courseId(), selectedId(ui->studentsTable), &error);
    finishAction(ok, error);
}
bool MainWindow::saveScreenshots(const QString &directory)
{
    if (!model.isReady() || !QDir().mkpath(directory)) return false;
    setMinimumSize(1080, 720);
    resize(1080, 720);
    auto capture = [&](const QString &name) {
        QApplication::processEvents();
        return grab().save(QDir(directory).filePath(name), "PNG");
    };
    ui->loginEdit->setText("teacher1");
    if (!capture("01_login.png")) return false;
    ui->passwordEdit->setText("teacher123"); signIn();
    if (!model.isLoggedIn()) return false;
    ui->tabs->setCurrentIndex(1); if (!capture("02_teacher_plan.png")) return false;
    ui->tabs->setCurrentIndex(2); if (!capture("03_teacher_schedule.png")) return false;
    ui->tabs->setCurrentIndex(3); if (!capture("04_teacher_grades.png")) return false;
    ui->tabs->setCurrentIndex(4); if (!capture("05_teacher_students.png")) return false;
    model.logout(); ui->courseCombo->clear();
    ui->loginEdit->setText("student1"); ui->passwordEdit->setText("student123"); signIn();
    if (!model.isLoggedIn()) return false;
    if (!capture("06_student_courses.png")) return false;
    ui->tabs->setCurrentIndex(3);
    return capture("07_student_grades.png");
}
