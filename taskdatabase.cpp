#include "taskdatabase.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QStandardPaths>
#include <QUuid>

TaskDatabase::TaskDatabase() = default;

TaskDatabase::~TaskDatabase()
{
    const auto name = m_db.connectionName();
    if (m_db.isValid())
        m_db.close();
    m_db = {};
    if (!name.isEmpty())
        QSqlDatabase::removeDatabase(name);
}

QString TaskDatabase::path()
{
    const auto dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath(QStringLiteral("tasks.sqlite"));
}

bool TaskDatabase::open(QString &error)
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        error = QStringLiteral("Драйвер QSQLITE недоступен.");
        return false;
    }
    const auto file = path();
    const QFileInfo info(file);
    if (file.isEmpty() || !QDir().mkpath(info.absolutePath())) {
        error = QStringLiteral("Не удалось создать каталог базы: %1").arg(file);
        return false;
    }
    if ((info.exists() && !info.isFile()) || info.isSymLink()) {
        error = QStringLiteral("Путь к базе не является обычным файлом: %1").arg(file);
        return false;
    }
    if (!m_db.isValid())
        m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QUuid::createUuid().toString());
    m_db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=3000"));
    m_db.setDatabaseName(file);
    if (!m_db.open()) {
        error = m_db.lastError().text();
        return false;
    }
    return true;
}
