#ifndef MAINWINDOW_H
#define MAINWINDOW_H
#include "coursemodel.h"
#include <QMainWindow>
class QTableWidget;
namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString &path, QWidget *parent = nullptr);
    ~MainWindow();
    bool saveScreenshots(const QString &directory);
private:
    Ui::MainWindow *ui;
    CourseModel model;
    int courseId() const;
    bool teacher() const;
    int selectedId(QTableWidget *table) const;
    void signIn();
    void signOut();
    void refreshCourses(int preferred = 0);
    void refreshDetails();
    void updateActions();
    void finishAction(bool success, const QString &error, int preferred = 0);
    bool confirm(const QString &text);
    void editCourse(bool create);
    void editPlan(bool create);
    void editLesson(bool create);
    void editGrade(bool create);
    void enrollStudent();
    void removeSelected(const QString &kind);
};
#endif
