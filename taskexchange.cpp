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
}
