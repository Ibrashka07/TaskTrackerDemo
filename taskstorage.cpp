#include "taskstorage.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr int formatVersion = 1;
}

bool TaskStorage::save(const QString &path, const QStringList &tasks, QString &error)
{
    error.clear();
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath())) {
        error = QStringLiteral("Не удалось создать каталог данных приложения: %1").arg(path);
        return false;
    }
    const QJsonObject root{{"formatVersion", formatVersion},
                           {"tasks", QJsonArray::fromStringList(tasks)}};
    const auto bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        error = QStringLiteral("Не удалось сохранить %1:\n%2").arg(path, file.errorString());
        return false;
    }
    return true;
}

bool TaskStorage::load(const QString &path, QStringList &tasks, QString &error)
{
    error.clear();
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile() || !info.isReadable()) {
        error = QStringLiteral("Файл не найден, не является обычным файлом или недоступен для чтения:\n%1").arg(path);
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    const auto bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return false;
    }
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = QStringLiteral("Ошибка разбора JSON (байт %1): %2")
                    .arg(parseError.offset).arg(parseError.errorString());
        return false;
    }
    const auto root = doc.object();
    const auto list = root.value("tasks");
    if (!doc.isObject() || root.value("formatVersion").toInt(-1) != formatVersion || !list.isArray()) {
        error = QStringLiteral("Некорректная структура JSON или неизвестная версия формата.");
        return false;
    }
    QStringList loaded;
    for (const auto &task : list.toArray()) {
        if (!task.isString()) {
            error = QStringLiteral("Каждая задача в JSON должна быть строкой.");
            return false;
        }
        loaded.append(task.toString());
    }
    tasks = loaded; // Не меняем модель при частичном или ошибочном чтении.
    return true;
}

QString TaskStorage::path()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath(QStringLiteral("tasks.json"));
}
