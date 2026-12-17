#include "mainwindow.h"
#include "applog.h"
#include <QDebug>
#include <QApplication>
#include <cstring>

int main(int argc, char *argv[])
{
    QCoreApplication::setOrganizationName(QStringLiteral("University"));
    bool demoProfile = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--demo-profile") == 0) demoProfile = true;
    QCoreApplication::setApplicationName(demoProfile ? QStringLiteral("TaskTrackerDemo-Lab18-Demo")
                                                     : QStringLiteral("TaskTrackerDemo"));
    const auto logFile = AppLog::install();
    if (logFile.isEmpty())
        qCritical() << "Не удалось открыть журнал приложения";
    else
        qDebug() << "[APP] Запуск TaskTrackerDemo";
    QApplication a(argc, argv);
    a.setStyle("Fusion");
    MainWindow w;
    w.show();
    const int result = a.exec();
    qDebug() << "[APP] Завершение, код:" << result;
    return result;
}
