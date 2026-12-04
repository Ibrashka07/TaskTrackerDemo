#ifndef TASKIMPORTER_H
#define TASKIMPORTER_H

#include <QObject>
#include <QStringList>
#include <QMutex>

// НОВОЕ (ЛР9): Рабочий объект для фонового импорта задач из файла.
// НЕ наследует QThread. Переносится в поток через moveToThread().
//
// ЗАЩИТА: Q_OBJECT обязателен. Без него MOC не сгенерирует реализацию
// сигналов, и линкер выдаст undefined reference.
class TaskImporter : public QObject
{
    Q_OBJECT
public:
    explicit TaskImporter(QObject *parent = nullptr);

    // Потокобезопасные методы (вызываются из GUI-потока напрямую).
    // ЗАЩИТА (ЛР9): меняют/читают данные только под мьютексом и не трогают GUI,
    // поэтому легально вызывать их из главного потока, пока воркер работает.
    void cancel();
    QStringList currentTasks() const;

public slots:
    // НОВОЕ (ЛР9): Слот, который выполняется в РАБОЧЕМ потоке.
    // Вызывается через сигнал startImport (см. MainWindow).
    void importFromFile(const QString &path);

signals:
    // Сигналы для GUI (передаются через Qt::QueuedConnection).
    void progressChanged(int percent);
    void taskImported(const QString &task);
    void finished(int totalTasks, qint64 elapsedMs);
    void errorOccurred(const QString &message);
    void cancelled();

private:
    mutable QMutex m_mutex;           // НОВОЕ (ЛР9): защищает m_tasks и m_cancelRequested
    QStringList m_tasks;              // Накопленные задачи
    bool m_cancelRequested = false;   // Флаг отмены
};

#endif // TASKIMPORTER_H