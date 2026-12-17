#include "taskexchange.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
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
    if (!query.exec(QStringLiteral("SELECT id,title,priority,legacy,completed,due_date FROM tasks ORDER BY id")))
        return fail(error, query.lastError().text());
    Records result;
    while (query.next())
        result.append({query.value(0).toLongLong(), query.value(1).toString(),
                       query.value(2).toInt(), query.value(3).toInt(), query.value(4).toBool(),
                       QDate::fromString(query.value(5).toString(), Qt::ISODate)});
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

bool encodeTxt(const Records &records, QByteArray &out, QString &error)
{
    QByteArray bytes;
    for (const auto &record : records) {
        const auto title = record.title.trimmed();
        if (title.isEmpty() || title.contains(QLatin1Char('\r')) || title.contains(QLatin1Char('\n')))
            return fail(error, QStringLiteral("Название нельзя записать одной строкой. Используйте экспорт JSON или XML."));
        bytes.append(title.toUtf8());
        bytes.append('\n');
        if (bytes.size() > maxBytes)
            return fail(error, QStringLiteral("Документ превышает 16 МБ."));
    }
    out = std::move(bytes);
    return true;
}

QByteArray encode(const Records &records, Format format)
{
    if (format == Format::Xml) {
        QByteArray bytes;
        QXmlStreamWriter writer(&bytes);
        writer.setAutoFormatting(true);
        writer.writeStartDocument();
        writer.writeStartElement(QStringLiteral("tasktracker"));
        writer.writeAttribute(QStringLiteral("version"), QStringLiteral("2"));
        for (const auto &r : records) {
            writer.writeStartElement(QStringLiteral("task"));
            writer.writeAttribute(QStringLiteral("id"), QString::number(r.id));
            writer.writeAttribute(QStringLiteral("priority"), QString::number(r.priority));
            writer.writeAttribute(QStringLiteral("legacy"), QString::number(r.legacy));
            writer.writeAttribute(QStringLiteral("completed"), r.completed ? QStringLiteral("1") : QStringLiteral("0"));
            if (r.dueDate.isValid()) writer.writeAttribute(QStringLiteral("due_date"), r.dueDate.toString(Qt::ISODate));
            // An explicit numeric reference preserves a carriage return on XML readback.
            const auto parts = r.title.split(QLatin1Char('\r'));
            for (qsizetype i = 0; i < parts.size(); ++i) {
                if (i) writer.writeEntityReference(QStringLiteral("#13"));
                writer.writeCharacters(parts[i]);
            }
            writer.writeEndElement();
        }
        writer.writeEndDocument();
        return writer.hasError() ? QByteArray() : bytes;
    }
    QJsonArray tasks;
    for (const auto &r : records)
        tasks.append(QJsonObject{{"id", QString::number(r.id)}, {"title", r.title},
                                 {"priority", r.priority}, {"legacy", r.legacy}, {"completed", r.completed}, {"due_date", r.dueDate.isValid()
                                     ? QJsonValue(r.dueDate.toString(Qt::ISODate))
                                     : QJsonValue(QJsonValue::Null)}});
    return QJsonDocument(QJsonObject{{"format", QStringLiteral("TaskTrackerDemo")},
                                     {"version", 2}, {"tasks", tasks}}).toJson();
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
    if (format == Format::Xml) {
        QXmlStreamReader reader(bytes);
        while (!reader.atEnd() && !reader.isStartElement()) {
            if (reader.readNext() == QXmlStreamReader::DTD)
                return fail(error, QStringLiteral("Декларация DTD в файле задач не допускается."));
        }
        const auto version = reader.attributes().value(QLatin1String("version")).toString();
        if (!reader.isStartElement() || reader.name() != QLatin1String("tasktracker")
            || (version != QLatin1String("1") && version != QLatin1String("2")))
            return fail(error, QStringLiteral("Это не XML-файл задач TaskTrackerDemo версии 1 или 2."));
        while (reader.readNextStartElement()) {
            if (reader.name() != QLatin1String("task"))
                return fail(error, QStringLiteral("Неожиданный элемент XML: %1.").arg(reader.name().toString()));
            const auto attrs = reader.attributes();
            bool idOk, priorityOk, legacyOk;
            const auto id = attrs.value(QLatin1String("id")).toLongLong(&idOk);
            const auto priority = attrs.value(QLatin1String("priority")).toInt(&priorityOk);
            const auto legacy = attrs.value(QLatin1String("legacy")).toInt(&legacyOk);
            const auto done = attrs.value(QLatin1String("completed")).toString();
            if (version == QLatin1String("2") && done != QLatin1String("0") && done != QLatin1String("1"))
                return fail(error, QStringLiteral("У задачи отсутствует корректный статус."));
            const auto dateString = attrs.value(QLatin1String("due_date")).toString();
            const auto dueDate = QDate::fromString(dateString, Qt::ISODate);
            if (!dateString.isEmpty() && (!dueDate.isValid() || dueDate.toString(Qt::ISODate) != dateString))
                return fail(error, QStringLiteral("Неверная дата задачи."));
            const auto title = reader.readElementText();
            if (reader.hasError()) break;
            if (!idOk || !priorityOk || !legacyOk)
                return fail(error, QStringLiteral("Запись %1: неверные атрибуты.").arg(result.size() + 1));
            if (!appendRecord(result, ids, {id, title, priority, legacy, version == QLatin1String("2") && done == QLatin1String("1"), dueDate}, error))
                return false;
        }
        if (reader.isCharacters() && !reader.isWhitespace())
            return fail(error, QStringLiteral("Вне задачи найден неожиданный текст."));
        while (!reader.atEnd()) reader.readNext();
        if (reader.hasError())
            return fail(error, QStringLiteral("Повреждённый XML (строка %1): %2")
                       .arg(reader.lineNumber()).arg(reader.errorString()));
        out = std::move(result);
        return true;
    }
    QJsonParseError parsing;
    const auto doc = QJsonDocument::fromJson(bytes, &parsing);
    if (parsing.error != QJsonParseError::NoError)
        return fail(error, QStringLiteral("Повреждённый JSON: %1").arg(parsing.errorString()));
    const auto root = doc.object();
    const auto tasks = root.value("tasks");
    const auto version = root.value("version").toDouble();
    if (root.value("format").toString() != QLatin1String("TaskTrackerDemo")
        || (version != 1.0 && version != 2.0) || !tasks.isArray())
        return fail(error, QStringLiteral("Это не файл задач TaskTrackerDemo версии 1 или 2."));
    for (const auto &item : tasks.toArray()) {
        const auto obj = item.toObject();
        bool idOk;
        const auto id = obj.value("id").toString().toLongLong(&idOk);
        if (!idOk || !obj.value("title").isString())
            return fail(error, QStringLiteral("Запись %1: отсутствует ID или название.").arg(result.size() + 1));
        if (version == 2.0 && !obj.value("completed").isBool())
            return fail(error, QStringLiteral("У задачи отсутствует корректный статус."));
        const auto dateValue = obj.value("due_date");
        const auto dateString = dateValue.toString();
        const auto dueDate = QDate::fromString(dateString, Qt::ISODate);
        if (!dateValue.isNull() && !dateValue.isUndefined()
            && (!dateValue.isString() || !dueDate.isValid() || dueDate.toString(Qt::ISODate) != dateString))
            return fail(error, QStringLiteral("Неверная дата задачи."));
        if (!appendRecord(result, ids, {id, obj.value("title").toString(),
                           obj.value("priority").toInt(-1), obj.value("legacy").toInt(-1), version == 2.0 && obj.value("completed").toBool(), dueDate}, error))
            return false;
    }
    out = std::move(result);
    return true;
}

bool validateNew(const Records &records, QString &error)
{
    if (records.isEmpty() || records.size() > 500)
        return fail(error, QStringLiteral("За один раз можно добавить от 1 до 500 задач."));
    static const QRegularExpression controls(QStringLiteral("\\p{Cc}"));
    QSet<QString> titles;
    for (const auto &record : records) {
        const auto title = record.title.trimmed();
        if (title.isEmpty() || title.size() > 1000 || controls.match(title).hasMatch()
            || record.priority < 1 || record.priority > 5)
            return fail(error, QStringLiteral("В списке есть неверное название или приоритет задачи."));
        const auto normalized = title.toCaseFolded();
        if (titles.contains(normalized))
            return fail(error, QStringLiteral("В загруженном списке повторяются названия задач."));
        titles.insert(normalized);
    }
    return true;
}

bool appendNew(QSqlDatabase db, const Records &records, QString &error)
{
    if (!validateNew(records, error)) return false;
    if (!db.transaction()) return fail(error, db.lastError().text());
    QSqlQuery query(db);
    const auto rollback = [&] {
        const auto message = query.lastError().isValid() ? query.lastError().text() : db.lastError().text();
        query.finish();
        db.rollback();
        return fail(error, message);
    };
    if (!query.prepare(QStringLiteral(
            "INSERT INTO tasks(title,priority,completed,due_date) VALUES(?,?,?,?)")))
        return rollback();
    for (const auto &record : records) {
        query.bindValue(0, record.title.trimmed());
        query.bindValue(1, record.priority);
        query.bindValue(2, int(record.completed));
        query.bindValue(3, record.dueDate.isValid() ? QVariant(record.dueDate.toString(Qt::ISODate)) : QVariant());
        if (!query.exec()) return rollback();
    }
    query.finish();
    if (!db.commit()) return rollback();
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
        || !query.prepare(QStringLiteral("INSERT INTO tasks(id,title,priority,legacy,completed,due_date) VALUES(?,?,?,?,?,?)")))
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
            query.bindValue(4, int(r.completed));
            query.bindValue(5, r.dueDate.isValid() ? QVariant(r.dueDate.toString(Qt::ISODate)) : QVariant());
            if (!query.exec()) return rollback();
        }
    }
    query.finish();
    if (!db.commit()) return rollback();
    return true;
}
}
