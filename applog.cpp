#include "applog.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QStandardPaths>
#include <QtLogging>
#include <cstdio>

namespace {
struct State {
    QMutex mutex;
    QString path;
    QtMessageHandler previous = nullptr;
};
State &state() {
    static State *const value = new State;
    return *value;
}
const char *level(QtMsgType type) {
    switch (type) {
    case QtDebugMsg: return "DEBUG";
    case QtInfoMsg: return "INFO";
    case QtWarningMsg: return "WARNING";
    case QtCriticalMsg: return "CRITICAL";
    case QtFatalMsg: return "FATAL";
    }
    return "UNKNOWN";
}
void capture(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    static thread_local bool inside = false;
    if (inside)
        return;
    inside = true;
    QString line = message;
    line.replace(QLatin1Char('\\r'), QStringLiteral("\\r"));
    line.replace(QLatin1Char('\\n'), QStringLiteral("\\n"));
    const auto bytes = QStringLiteral("%1 [%2] %3\n")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
             QString::fromLatin1(level(type)), line).toUtf8();
    bool written = false;
    {
        QMutexLocker lock(&state().mutex);
        QFile file(state().path);
        written = file.open(QIODevice::WriteOnly | QIODevice::Append)
                && file.write(bytes) == bytes.size() && file.flush();
    }
    if (state().previous && state().previous != capture)
        state().previous(type, context, message);
    else if (!written || type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
        std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stderr);
    inside = false;
}
}

QString AppLog::install() {
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (folder.isEmpty() || !QDir().mkpath(folder))
        return {};
    state().path = QDir(folder).filePath(QStringLiteral("log.txt"));
    QFile file(state().path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
        return {};
    file.close();
    state().previous = qInstallMessageHandler(capture);
    return state().path;
}
