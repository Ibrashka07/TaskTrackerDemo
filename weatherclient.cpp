#include "weatherclient.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>
namespace
{
constexpr int kTimeoutMs = 15000;
const char kTagGeocoding[] = "geocoding";
const char kTagWeather[] = "weather";
QString fileKeyForCity(const QString &city)
{
    QString result = city.toLower().trimmed();
    for (QChar &symbol : result)
    {
        if (!symbol.isLetterOrNumber())
            symbol = QLatin1Char('_');
    }
    return result;
}
} // namespace
WeatherClient::WeatherClient(QObject *parent)
    : WeatherClient(QUrl(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search")),
                    QUrl(QStringLiteral("https://api.open-meteo.com/v1/forecast")), kTimeoutMs, parent)
{
}

WeatherClient::WeatherClient(const QUrl &geocodingUrl, const QUrl &forecastUrl, int timeoutMs, QObject *parent)
    : QObject(parent), m_manager(new QNetworkAccessManager(this)), m_geocodingUrl(geocodingUrl),
      m_forecastUrl(forecastUrl), m_timeoutMs(qMax(1, timeoutMs))
{
    connect(m_manager, &QNetworkAccessManager::finished, this, &WeatherClient::onFinished);
    connect(this, &WeatherClient::requestFailed, this, &WeatherClient::errorOccurred);
    m_deadline.setSingleShot(true);
    connect(&m_deadline, &QTimer::timeout, this, [this] {
        if (!m_pending)
            return;
        cancel();
        emit requestFailed(QStringLiteral("Истекло время ожидания ответа (таймаут)"));
    });
}
QString WeatherClient::cacheDirectory()
{
    const QString dir = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
                            .filePath(QStringLiteral("weather-cache"));
    QDir().mkpath(dir);
    return dir;
}
QString WeatherClient::cachePathFor(const QString &city)
{
    return QDir(cacheDirectory()).filePath(fileKeyForCity(city) + QStringLiteral(".json"));
}
QNetworkRequest WeatherClient::makeRequest(const QUrl &url, const QString &tag) const
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "TaskTrackerDemo/1.0 (educational project)");
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(m_timeoutMs + 1000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    // Метка этапа: по ней общий обработчик понимает, какой это ответ.
    request.setAttribute(QNetworkRequest::User, tag);
    return request;
}
void WeatherClient::requestWeather(const QString &city)
{
    const QString trimmed = city.trimmed();
    if (trimmed.isEmpty())
    {
        emit requestFailed(QStringLiteral("Не указан город"));
        return;
    }
    if (m_pending)
    {
        emit logLine(QStringLiteral("[HTTP] предыдущий запрос отменён"));
        m_pending->abort();
    }
    m_requestedCity = trimmed;
    startGeocoding(trimmed);
}
void WeatherClient::startGeocoding(const QString &city)
{
    QUrl url(m_geocodingUrl);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("name"), city);
    query.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("language"), QStringLiteral("ru"));
    query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
    url.setQuery(query);
    emit stageChanged(QStringLiteral("Поиск координат города"));
    emit logLine(QStringLiteral("[HTTP] GET %1").arg(url.toString()));
    m_pending = m_manager->get(makeRequest(url, QLatin1String(kTagGeocoding)));
    m_deadline.start(m_timeoutMs);
}
void WeatherClient::startWeather(const Place &place)
{
    m_place = place;
    QUrl url(m_forecastUrl);
    QUrlQuery query;
    // Координаты форматируются с точкой: региональная запятая сломала бы параметр.
    query.addQueryItem(QStringLiteral("latitude"), QString::number(place.latitude, 'f', 4));
    query.addQueryItem(QStringLiteral("longitude"), QString::number(place.longitude, 'f', 4));
    query.addQueryItem(QStringLiteral("current"),
                       QStringLiteral("temperature_2m,relative_humidity_2m,apparent_temperature,"
                                      "pressure_msl,wind_speed_10m,weather_code"));
    query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
    query.addQueryItem(QStringLiteral("wind_speed_unit"), QStringLiteral("ms"));
    url.setQuery(query);
    emit stageChanged(QStringLiteral("Запрос текущей погоды"));
    emit logLine(QStringLiteral("[HTTP] GET %1").arg(url.toString()));
    m_pending = m_manager->get(makeRequest(url, QLatin1String(kTagWeather)));
    m_deadline.start(m_timeoutMs);
}
void WeatherClient::onFinished(QNetworkReply *reply)
{
    if (!reply)
        return;
    reply->deleteLater(); // ответ принадлежит нам и должен быть освобождён
    if (m_pending != reply)
        return; // поздний ответ уже отменённого запроса
    m_pending.clear();
    m_deadline.stop();
    const QString tag = reply->request().attribute(QNetworkRequest::User).toString();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->isOpen() ? reply->readAll() : QByteArray{};
    if (reply->error() == QNetworkReply::OperationCanceledError)
    {
        emit logLine(QStringLiteral("[HTTP] запрос отменён, этап %1").arg(tag));
        return; // отмена не является сбоем сети
    }
    emit logLine(
        QStringLiteral("[HTTP] этап %1: код %2, тело %3 байт").arg(tag).arg(status).arg(body.size()));
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        const QString reason =
            reply->error() == QNetworkReply::TimeoutError ? QStringLiteral("Истекло время ожидания ответа")
            : status >= 400 ? QStringLiteral("Ошибка HTTP %1: %2").arg(status).arg(reply->errorString())
            : reply->error() != QNetworkReply::NoError
                ? QStringLiteral("Сеть недоступна: %1").arg(reply->errorString())
                : QStringLiteral("Ответ не разобран как JSON: %1").arg(parseError.errorString());
        emit requestFailed(reason);
        return;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("error")).toBool() || status >= 400)
    {
        emit requestFailed(QStringLiteral("Ошибка сервиса HTTP %1: %2")
                               .arg(status)
                               .arg(root.value(QStringLiteral("reason")).toString(reply->errorString())));
        return;
    }
    if (reply->error() != QNetworkReply::NoError)
    {
        emit requestFailed(QStringLiteral("Сетевая ошибка: %1").arg(reply->errorString()));
        return;
    }
    if (tag == QLatin1String(kTagGeocoding))
    {
        QString problem;
        const Place place = Place::fromSearchJson(root, &problem);
        if (!place.valid)
        {
            emit requestFailed(problem);
            return;
        }
        emit logLine(QStringLiteral("[GEO] %1 → широта %2, долгота %3")
                         .arg(place.display())
                         .arg(place.latitude)
                         .arg(place.longitude));
        startWeather(place); // второй запрос запускается отсюда, а не подряд
        return;
    }
    if (tag == QLatin1String(kTagWeather))
    {
        QString problem;
        const WeatherData data = WeatherData::fromApiJson(root, m_place, &problem);
        if (!data.valid)
        {
            emit requestFailed(problem);
            return;
        }
        if (reply->error() != QNetworkReply::NoError)
        {
            emit requestFailed(QStringLiteral("Запрос завершился с ошибкой: %1").arg(reply->errorString()));
            return;
        }
        saveToCache(m_requestedCity, root, m_place);
        emit logLine(QStringLiteral("[PARSE] %1").arg(data.summary()));
        emit stageChanged(QStringLiteral("Готово"));
        emit dataReceived(root);
        emit weatherReceived(data, false);
        return;
    }
    emit requestFailed(QStringLiteral("Ответ не распознан: неизвестная метка этапа"));
}
void WeatherClient::saveToCache(const QString &city, const QJsonObject &payload, const Place &place)
{
    QJsonObject placeObject;
    placeObject[QStringLiteral("name")] = place.name;
    placeObject[QStringLiteral("country")] = place.country;
    placeObject[QStringLiteral("region")] = place.region;
    placeObject[QStringLiteral("latitude")] = place.latitude;
    placeObject[QStringLiteral("longitude")] = place.longitude;
    QJsonObject wrapper;
    wrapper[QStringLiteral("savedAt")] = QDateTime::currentDateTime().toString(Qt::ISODate);
    wrapper[QStringLiteral("city")] = city;
    wrapper[QStringLiteral("place")] = placeObject;
    wrapper[QStringLiteral("payload")] = payload;
    QSaveFile file(cachePathFor(city));
    if (!file.open(QIODevice::WriteOnly))
    {
        emit logLine(QStringLiteral("[CACHE] не удалось открыть файл: %1").arg(file.errorString()));
        return;
    }
    const QByteArray bytes = QJsonDocument(wrapper).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size())
    {
        emit logLine(QStringLiteral("[CACHE] запись не завершена: %1").arg(file.errorString()));
        return;
    }
    if (!file.commit())
    {
        emit logLine(QStringLiteral("[CACHE] запись не зафиксирована: %1").arg(file.errorString()));
        return;
    }
    emit logLine(QStringLiteral("[CACHE] сохранено %1 байт для города %2").arg(bytes.size()).arg(city));
}
bool WeatherClient::loadFromCache(const QString &city, WeatherData *data, QString *error, QDateTime *savedAt, bool allowStale)
{
    QFile file(cachePathFor(city));
    if (!file.exists())
    {
        if (error)
            *error = QStringLiteral("Сохранённых данных для города %1 нет").arg(city);
        return false;
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = QStringLiteral("Не удалось открыть кэш: %1").arg(file.errorString());
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        if (error)
            *error = QStringLiteral("Кэш повреждён: %1").arg(parseError.errorString());
        return false;
    }
    const QJsonObject wrapper = document.object();
    const QJsonObject placeObject = wrapper.value(QStringLiteral("place")).toObject();
    Place place;
    place.name = placeObject.value(QStringLiteral("name")).toString();
    place.country = placeObject.value(QStringLiteral("country")).toString();
    place.region = placeObject.value(QStringLiteral("region")).toString();
    place.latitude = placeObject.value(QStringLiteral("latitude")).toDouble();
    place.longitude = placeObject.value(QStringLiteral("longitude")).toDouble();
    place.valid = true;
    QString problem;
    const WeatherData parsed =
        WeatherData::fromApiJson(wrapper.value(QStringLiteral("payload")).toObject(), place, &problem);
    if (!parsed.valid)
    {
        if (error)
            *error = QStringLiteral("Кэш не содержит пригодных данных: %1").arg(problem);
        return false;
    }
    const QDateTime stamp =
        QDateTime::fromString(wrapper.value(QStringLiteral("savedAt")).toString(), Qt::ISODate);
    const qint64 age = stamp.isValid() ? stamp.secsTo(QDateTime::currentDateTimeUtc()) : -1;
    if (age < 0 || (!allowStale && age >= maxCacheAgeSeconds)) {
        if (error)
            *error = age < 0 ? QStringLiteral("В кэше неверное время получения.")
                             : QStringLiteral("Кэш устарел (%1 мин.). Получите погоду снова.").arg(age / 60);
        return false;
    }
    if (savedAt) *savedAt = stamp;
    if (data) *data = parsed;
    emit logLine(QStringLiteral("[CACHE] прочитан кэш города %1, возраст %2 с").arg(city).arg(age));
    return true;
}

void WeatherClient::cancel()
{
    m_deadline.stop();
    auto pending = m_pending;
    m_pending.clear();
    if (pending)
        pending->abort();
}
