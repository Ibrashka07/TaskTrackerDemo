#ifndef TASKEXCHANGE_H
#define TASKEXCHANGE_H
#include <QByteArray>
#include <QList>
#include <QSqlDatabase>
#include <QString>

namespace TaskExchange {
struct Record {
    qint64 id;
    QString title;
    int priority;
    int legacy;
};
using Records = QList<Record>;
enum class Format { Json, Xml };
QString directory();
bool readAll(QSqlDatabase db, Records &out, QString &error);
bool replaceAll(QSqlDatabase db, const Records &records, QString &error);
QByteArray encode(const Records &records, Format format);
bool decode(const QByteArray &bytes, Format format, Records &out, QString &error);
bool save(const QString &path, const QByteArray &bytes, QString &error);
bool load(const QString &path, QByteArray &bytes, QString &error);
}
#endif
