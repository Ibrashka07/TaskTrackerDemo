#ifndef TASKSTORAGE_H
#define TASKSTORAGE_H

#include <QStringList>

// Версия описывает схему файла, не версию приложения.
namespace TaskStorage {
QString path();
bool save(const QString &path, const QStringList &tasks, QString &error);
bool load(const QString &path, QStringList &tasks, QString &error);
}

#endif
