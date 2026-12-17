#ifndef PLATFORMINTEGRATION_H
#define PLATFORMINTEGRATION_H

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QtSystemDetection>

namespace PlatformIntegration {

// These branches are selected by the compiler, not by guessing from a path.
inline QString platformName()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Windows");
#elif defined(Q_OS_LINUX)
    return QStringLiteral("Linux");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macOS");
#else
    return QCoreApplication::translate("PlatformIntegration", "Другая платформа");
#endif
}

inline QString nativeAppDataPath()
{
    const auto path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir::toNativeSeparators(path);
}

} // namespace PlatformIntegration
#endif // PLATFORMINTEGRATION_H
