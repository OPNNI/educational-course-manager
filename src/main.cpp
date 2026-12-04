#include "mainwindow.h"
#include <QApplication>
#include <QLibraryInfo>
#include <QLockFile>
#include <QDir>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>

int main(int argc, char *argv[])
{
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication app(argc, argv);
    app.setApplicationName("CourseManager");
    app.setOrganizationName("CourseProjects");
    app.setStyle("Fusion");
    QTranslator translator;
    if (translator.load("qtbase_ru", app.applicationDirPath() + "/translations")
        || translator.load("qtbase_ru", QLibraryInfo::location(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&translator);
    const QStringList arguments = app.arguments();
    const int index = arguments.indexOf("--screenshots");
    const bool screenshots = index >= 0 && index + 1 < arguments.size();
    // Снимки используют отдельные данные и не меняют рабочую базу.
    QTemporaryDir temporary;
    if (screenshots && !temporary.isValid()) return 1;
    const QString directory = screenshots ? temporary.path()
        : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(directory);
    QLockFile lock(directory + "/courses.lock");
    if (!lock.tryLock(0)) {
        QMessageBox::warning(nullptr, QStringLiteral("Запуск программы"),
            QStringLiteral("Хранилище уже открыто в другом окне или недоступно. "
                           "Переключайте пользователей внутри одного окна программы."));
        return 1;
    }
    MainWindow window(directory + "/courses.json");
    window.show();
    if (screenshots)
        QTimer::singleShot(150, [&] { app.exit(window.saveScreenshots(arguments.at(index + 1)) ? 0 : 1); });
    return app.exec();
}
