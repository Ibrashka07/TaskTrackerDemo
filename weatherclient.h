#ifndef WEATHERCLIENT_H
#define WEATHERCLIENT_H
#include <QDateTime>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>
#include "weatherdata.h"
class QNetworkAccessManager;
class QNetworkRequest;
class QUrl;
// Сетевой слой: цепочка из двух запросов, разбор ответов, кэширование.
// Класс вводит собственные сигналы, поэтому метаобъектный макрос обязателен.
class WeatherClient : public QObject
{
    Q_OBJECT
  public:
    explicit WeatherClient(QObject *parent = nullptr);
    WeatherClient(const QUrl &geocodingUrl, const QUrl &forecastUrl, int timeoutMs, QObject *parent = nullptr);
    void requestWeather(const QString &city);
    void cancel();
    bool loadFromCache(const QString &city, WeatherData *data, QString *error, QDateTime *savedAt = nullptr,
                       bool allowStale = false);
    static constexpr qint64 maxCacheAgeSeconds = 3600;
    static QString cacheDirectory();
  signals:
    void dataReceived(const QJsonObject &data);
    void errorOccurred(const QString &message);
    void weatherReceived(const WeatherData &data, bool fromCache);
    void requestFailed(const QString &message);
    void stageChanged(const QString &stage);
    void logLine(const QString &line);
  private slots:
    void onFinished(QNetworkReply *reply);

  private:
    void startGeocoding(const QString &city);
    void startWeather(const Place &place);
    QNetworkRequest makeRequest(const QUrl &url, const QString &tag) const;
    void saveToCache(const QString &city, const QJsonObject &payload, const Place &place);
    static QString cachePathFor(const QString &city);
    QNetworkAccessManager *m_manager = nullptr;
    QUrl m_geocodingUrl;
    QUrl m_forecastUrl;
    int m_timeoutMs;
    QTimer m_deadline;
    QPointer<QNetworkReply> m_pending;
    QString m_requestedCity;
    Place m_place;
};
#endif // WEATHERCLIENT_H
