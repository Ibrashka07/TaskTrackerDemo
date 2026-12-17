#ifndef TASKDATABASE_H
#define TASKDATABASE_H

#include <QSqlDatabase>
#include <QStringList>

class TaskDatabase
{
public:
    TaskDatabase();
    ~TaskDatabase();
    Q_DISABLE_COPY(TaskDatabase)

    enum Column { Id, Title, Priority, Legacy, Completed, DueDate };
    bool open(QString &error, const QString &filePath = {});
    bool ensureSchema(QString &error);
    bool replaceAll(const QStringList &titles, QString &error);
    int taskCount() const;
    bool taskProgress(int &completed, int &total) const;
    QSqlDatabase connection() const { return m_db; }
    static QString path();

private:
    QSqlDatabase m_db;
};

#endif
