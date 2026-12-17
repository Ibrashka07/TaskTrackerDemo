#include "mainwindow.h"
#include "applog.h"
#include <QDebug>
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("University"));
    QCoreApplication::setApplicationName(QStringLiteral("TaskTrackerDemo"));
    const auto logFile = AppLog::install();
    if (logFile.isEmpty())
        qCritical() << "Не удалось открыть журнал приложения";
    else
        qDebug() << "[APP] Запуск TaskTrackerDemo";
    a.setStyle("Fusion");
    MainWindow w;
    w.show();
    const int result = a.exec();
    qDebug() << "[APP] Завершение, код:" << result;
    return result;
}
