#include "taskexchange.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>
#include <QXmlStreamReader>
#include <QXmlStreamWriter>

namespace TaskExchange {
namespace {
constexpr qint64 maxBytes = 16 * 1024 * 1024;
bool fail(QString &error, const QString &message) { error = message; return false; }
}

QString directory()
{
    const auto base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty())
        return {};
    const auto path = QDir(base).filePath(QStringLiteral("exports"));
    return QDir().mkpath(path) ? path : QString();
}

bool readAll(QSqlDatabase db, Records &out, QString &error)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral("SELECT id,title,priority,legacy FROM tasks ORDER BY id")))
        return fail(error, query.lastError().text());
    Records result;
    while (query.next())
        result.append({query.value(0).toLongLong(), query.value(1).toString(),
                       query.value(2).toInt(), query.value(3).toInt()});
    if (query.lastError().isValid())
        return fail(error, query.lastError().text());
    out = std::move(result);
    return true;
}

bool save(const QString &path, const QByteArray &bytes, QString &error)
{
    if (bytes.size() > maxBytes)
        return fail(error, QStringLiteral("Документ превышает 16 МБ."));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return fail(error, file.errorString());
    return true;
}

QByteArray encode(const Records &records, Format format)
{
    if (format != Format::Json)
        return {};
    QJsonArray tasks;
    for (const auto &r : records)
        tasks.append(QJsonObject{{"id", QString::number(r.id)}, {"title", r.title},
                                 {"priority", r.priority}, {"legacy", r.legacy}});
    return QJsonDocument(QJsonObject{{"format", QStringLiteral("TaskTrackerDemo")},
                                     {"version", 1}, {"tasks", tasks}}).toJson();
}

bool load(const QString &path, QByteArray &bytes, QString &error)
{
    QFile file(path);
    if (!file.exists())
        return fail(error, QStringLiteral("Файл не найден."));
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, file.errorString());
    auto data = file.read(maxBytes + 1);
    if (file.error() != QFileDevice::NoError)
        return fail(error, file.errorString());
    if (data.size() > maxBytes || !file.atEnd())
        return fail(error, QStringLiteral("Документ превышает 16 МБ."));
    bytes = std::move(data);
    return true;
}

namespace {
bool appendRecord(Records &out, QSet<qint64> &ids, Record r, QString &error)
{
    if (r.id < 1 || ids.contains(r.id) || r.priority < 1 || r.priority > 5
        || (r.legacy != 0 && r.legacy != 1) || (r.legacy == 0 && r.title.trimmed().isEmpty()))
        return fail(error, QStringLiteral("Запись %1: неверные поля или повторяющийся ID.").arg(out.size() + 1));
    ids.insert(r.id);
    out.append(std::move(r));
    return true;
}
}

bool decode(const QByteArray &bytes, Format format, Records &out, QString &error)
{
    if (bytes.size() > maxBytes)
        return fail(error, QStringLiteral("Документ превышает 16 МБ."));
    Records result;
    QSet<qint64> ids;
    if (format != Format::Json)
        return fail(error, QStringLiteral("Неподдерживаемый формат."));
    QJsonParseError parsing;
    const auto doc = QJsonDocument::fromJson(bytes, &parsing);
    if (parsing.error != QJsonParseError::NoError)
        return fail(error, QStringLiteral("Повреждённый JSON: %1").arg(parsing.errorString()));
    const auto root = doc.object();
    const auto tasks = root.value("tasks");
    if (root.value("format").toString() != QLatin1String("TaskTrackerDemo")
        || root.value("version").toDouble() != 1.0 || !tasks.isArray())
        return fail(error, QStringLiteral("Это не файл задач TaskTrackerDemo версии 1."));
    for (const auto &item : tasks.toArray()) {
        const auto obj = item.toObject();
        bool idOk;
        const auto id = obj.value("id").toString().toLongLong(&idOk);
        if (!idOk || !obj.value("title").isString())
            return fail(error, QStringLiteral("Запись %1: отсутствует ID или название.").arg(result.size() + 1));
        if (!appendRecord(result, ids, {id, obj.value("title").toString(),
                           obj.value("priority").toInt(-1), obj.value("legacy").toInt(-1)}, error))
            return false;
    }
    out = std::move(result);
    return true;
}

bool replaceAll(QSqlDatabase db, const Records &records, QString &error)
{
    if (!db.transaction())
        return fail(error, db.lastError().text());
    QSqlQuery query(db);
    const auto rollback = [&] {
        const auto problem = query.lastError().isValid() ? query.lastError().text() : db.lastError().text();
        query.finish();
        db.rollback();
        return fail(error, problem);
    };
    if (!query.exec(QStringLiteral("DELETE FROM tasks"))
        || !query.prepare(QStringLiteral("INSERT INTO tasks(id,title,priority,legacy) VALUES(?,?,?,?)")))
        return rollback();
    // Historical rows can be duplicates. Insert new rows first, then legacy ones,
    // preserving the exact snapshot and leaving the live schema's triggers intact.
    for (int legacy : {0, 1}) {
        for (const auto &r : records) {
            if (r.legacy != legacy) continue;
            query.bindValue(0, r.id);
            query.bindValue(1, r.title.isNull() ? QStringLiteral("") : r.title);
            query.bindValue(2, r.priority);
            query.bindValue(3, r.legacy);
            if (!query.exec()) return rollback();
        }
    }
    query.finish();
    if (!db.commit()) return rollback();
    return true;
}
}
