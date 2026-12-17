#include "taskdatabase.h"
#include "taskstorage.h"
#include <QSqlQuery>
#include <QVariant>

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

bool TaskDatabase::open(QString &error, const QString &filePath)
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        error = QStringLiteral("Драйвер QSQLITE недоступен.");
        return false;
    }
    const auto file = filePath.isEmpty() ? path() : filePath;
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

namespace {
bool insertTitles(QSqlDatabase db, const QStringList &titles, bool legacy, QString &error)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral("INSERT INTO tasks(title, legacy) VALUES(?, ?)"))) {
        error = query.lastError().text();
        return false;
    }
    for (const auto &title : titles) {
        query.bindValue(0, title);
        query.bindValue(1, legacy ? 1 : 0);
        if (!query.exec()) {
            error = query.lastError().text();
            return false;
        }
    }
    return true;
}
}

bool TaskDatabase::ensureSchema(QString &error)
{
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("PRAGMA user_version")) || !query.next()) {
        error = query.lastError().text();
        return false;
    }
    const int version = query.value(0).toInt();
    query.finish();
    if (version == 2) {
        if (query.exec(QStringLiteral("SELECT id,title,priority,legacy,completed,due_date FROM tasks LIMIT 0")))
            return true;
        error = query.lastError().text();
        return false;
    }
    if (version == 1) {
        if (!m_db.transaction()) {
            error = m_db.lastError().text();
            return false;
        }
        if (query.exec(QStringLiteral("ALTER TABLE tasks ADD COLUMN completed INTEGER NOT NULL "
                                      "DEFAULT 0 CHECK(typeof(completed)='integer' AND completed IN (0,1))"))
            && query.exec(QStringLiteral("ALTER TABLE tasks ADD COLUMN due_date TEXT"))
            && query.exec(QStringLiteral("PRAGMA user_version=2")) && m_db.commit())
            return true;
        error = query.lastError().isValid() ? query.lastError().text() : m_db.lastError().text();
        m_db.rollback();
        return false;
    }
    if (version != 0 || !m_db.tables().isEmpty()) {
        error = QStringLiteral("Неподдерживаемая версия или неожиданная структура базы: %1").arg(version);
        return false;
    }
    QStringList initial;
    const auto oldPath = TaskStorage::path();
    const QFileInfo legacy(oldPath);
    if (legacy.exists() || legacy.isSymLink()) {
        if (!TaskStorage::load(oldPath, initial, error))
            return false; // Не создаём пустую схему поверх неудавшейся миграции.
    } else {
        initial = {QStringLiteral("Купить молоко"), QStringLiteral("Сделать ЛР9"),
                   QStringLiteral("Позвонить маме")};
    }

    if (!m_db.transaction()) {
        error = m_db.lastError().text();
        return false;
    }
    // Legacy-строки переносим как есть, включая исторические повторы.
    // Для новых строк проверяем уникальность, а для правок — только при смене названия.
    const QStringList statements{
        QStringLiteral("CREATE TABLE tasks (id INTEGER PRIMARY KEY AUTOINCREMENT,"
                       "title TEXT NOT NULL, priority INTEGER NOT NULL DEFAULT 1 "
                       "CHECK(typeof(priority)='integer' AND priority BETWEEN 1 AND 5), "
                       "legacy INTEGER NOT NULL DEFAULT 0 CHECK(legacy IN(0,1)), "
                       "completed INTEGER NOT NULL DEFAULT 0 CHECK(typeof(completed)='integer' AND completed IN(0,1)), "
                       "due_date TEXT, CHECK(legacy=1 OR length(trim(title))>0))"),
        QStringLiteral("CREATE INDEX idx_tasks_title ON tasks(title COLLATE NOCASE)"),
        QStringLiteral("CREATE TRIGGER tasks_unique_insert BEFORE INSERT ON tasks "
                       "WHEN NEW.legacy=0 AND EXISTS(SELECT 1 FROM tasks WHERE title=NEW.title COLLATE NOCASE) "
                       "BEGIN SELECT RAISE(ABORT, 'UNIQUE: tasks.title'); END"),
        QStringLiteral("CREATE TRIGGER tasks_unique_update BEFORE UPDATE OF title ON tasks "
                       "WHEN NEW.title<>OLD.title AND EXISTS(SELECT 1 FROM tasks "
                       "WHERE id<>OLD.id AND title=NEW.title COLLATE NOCASE) "
                       "BEGIN SELECT RAISE(ABORT, 'UNIQUE: tasks.title'); END"),
        QStringLiteral("CREATE TRIGGER tasks_nonblank_update BEFORE UPDATE OF title ON tasks "
                       "WHEN length(trim(NEW.title))=0 BEGIN SELECT RAISE(ABORT, 'CHECK: tasks.title'); END"),
    };
    for (const auto &sql : statements) {
        if (!query.exec(sql)) {
            error = query.lastError().text();
            m_db.rollback();
            return false;
        }
    }
    if (!insertTitles(m_db, initial, true, error)
        || !query.exec(QStringLiteral("PRAGMA user_version=2"))
        || !m_db.commit()) {
        if (error.isEmpty())
            error = query.lastError().isValid() ? query.lastError().text() : m_db.lastError().text();
        m_db.rollback();
        return false;
    }
    qInfo("[SQLITE] schema ready; initial tasks: %lld", static_cast<long long>(initial.size()));
    return true;
}

int TaskDatabase::taskCount() const
{
    QSqlQuery query(m_db);
    return query.exec(QStringLiteral("SELECT COUNT(*) FROM tasks")) && query.next()
        ? query.value(0).toInt() : -1;
}

bool TaskDatabase::taskProgress(int &completed, int &total) const
{
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT COALESCE(SUM(completed),0), COUNT(*) FROM tasks"))
        || !query.next())
        return false;
    completed = query.value(0).toInt();
    total = query.value(1).toInt();
    return true;
}

bool TaskDatabase::replaceAll(const QStringList &titles, QString &error)
{
    if (!m_db.transaction()) {
        error = m_db.lastError().text();
        return false;
    }
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("DELETE FROM tasks"))) {
        error = query.lastError().text();
        m_db.rollback();
        return false;
    }
    if (!insertTitles(m_db, titles, false, error)) {
        m_db.rollback();
        return false;
    }
    if (!m_db.commit()) {
        error = m_db.lastError().text();
        m_db.rollback();
        return false;
    }
    return true;
}
