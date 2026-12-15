#include "mainwindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("University"));
    QCoreApplication::setApplicationName(QStringLiteral("TaskTrackerDemo"));
    a.setStyle("Fusion");
    MainWindow w;
    w.show();
    return a.exec();
}
