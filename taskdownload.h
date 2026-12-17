#ifndef TASKDOWNLOAD_H
#define TASKDOWNLOAD_H

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QUrl>

class QTimer;

class TaskDownload final : public QObject
{
    Q_OBJECT
public:
    explicit TaskDownload(QObject *parent = nullptr);
    bool isActive() const { return bool(m_reply); }
    bool start(const QString &address);
    static QUrl validUrl(const QString &address);
signals:
    void activeChanged(bool active);
    void received(const QByteArray &bytes);
    void failed(const QString &reason);
private:
    void readChunk();
    void finish();
    void cancel(const QString &reason);
    QNetworkAccessManager m_manager;
    QPointer<QNetworkReply> m_reply;
    QTimer *m_timeout;
    QByteArray m_data;
    QString m_error;
};

#endif
