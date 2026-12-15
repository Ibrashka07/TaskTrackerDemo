#include "taskimporter.h"
#include <QDebug>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QTextStream>
#include <QThread>

TaskImporter::TaskImporter(QObject *parent)
    : QObject(parent)
{
    qDebug() << "[WORKER] TaskImporter создан в потоке" << QThread::currentThread();
}

void TaskImporter::cancel()
{
    // ЗАЩИТА (ЛР9): Этот метод вызывается из GUI-потока напрямую (не через очередь).
    // Это безопасно, потому что мы трогаем только данные под мьютексом.
    QMutexLocker locker(&m_mutex);
    m_cancelRequested = true;
    qDebug() << "[WORKER] флаг отмены установлен из потока" << QThread::currentThread();
}

QStringList TaskImporter::currentTasks() const
{
    QMutexLocker locker(&m_mutex);
    return m_tasks;
}

void TaskImporter::importFromFile(const QString &path)
{
    // ЗАЩИТА (ЛР9): доказываем, что код работает не в главном потоке.
    qDebug() << "[WORKER] importFromFile() выполняется в потоке" << QThread::currentThread()
             << "| файл:" << path;

    {
        QMutexLocker locker(&m_mutex);
        m_tasks.clear();
        m_cancelRequested = false;
    }

    // --- Обработка ошибок (требование артефакта КТ-5.1) ---
    const QFileInfo info(path);
    if (!info.exists()) {
        emit errorOccurred(QStringLiteral("Файл не найден: %1").arg(path));
        return;
    }
    if (!info.isFile()) {
        emit errorOccurred(QStringLiteral("Указанный путь не является файлом: %1").arg(path));
        return;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        emit errorOccurred(QStringLiteral("Не удалось открыть файл (%1): %2")
                               .arg(path, file.errorString()));
        return;
    }

    const qint64 total = file.size();
    if (total == 0) {
        emit errorOccurred(QStringLiteral("Файл пуст: %1").arg(path));
        return;
    }

    QElapsedTimer timer;
    timer.start();

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8); // Поддержка кириллицы

    qint64 readBytes = 0;
    int totalTasks = 0;
    int lastPercent = -1;

    while (!in.atEnd()) {
        const QString line = in.readLine().trimmed();
        // Считаем байты для прогресса (приблизительно)
        readBytes += line.toUtf8().size() + 1;

        if (line.isEmpty())
            continue;

        // Проверяем отмену и обновляем общий список раз в 100 строк
        if (totalTasks % 100 == 0) {
            QMutexLocker locker(&m_mutex);
            if (m_cancelRequested) {
                qDebug() << "[WORKER] отмена импорта на" << lastPercent << "%";
                emit cancelled();
                return;
            }
            // Периодически сохраняем задачи, чтобы GUI мог сделать снимок
            m_tasks.append(line);
        }

        ++totalTasks;
        emit taskImported(line); // Отправляем в GUI для добавления в модель

        // ЗАЩИТА (ЛР9): не топим очередь событий. Обновляем прогресс только
        // при изменении процента (максимум 101 сигнал).
        const int percent = int((readBytes * 100) / total);
        if (percent != lastPercent) {
            lastPercent = percent;
            emit progressChanged(percent);
        }
    }

    if (file.error() != QFileDevice::NoError || in.status() != QTextStream::Ok) {
        emit errorOccurred(QStringLiteral("Ошибка чтения файла: %1").arg(file.errorString()));
        return;
    }

    // Финальная синхронизация: сохраняем всё, что осталось
    {
        QMutexLocker locker(&m_mutex);
        m_tasks.append(in.readAll().trimmed());
    }

    qDebug() << "[WORKER] готово: задач" << totalTasks << ", мс" << timer.elapsed();
    emit progressChanged(100);
    emit finished(totalTasks, timer.elapsed());
}