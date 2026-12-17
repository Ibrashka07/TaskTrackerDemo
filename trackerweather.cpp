#include "trackerweather.h"
#include "weatherclient.h"
#include "inputvalidation.h"
#include <QDebug>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

TrackerWeather::TrackerWeather(QWidget *parent)
    : QDialog(parent), m_client(new WeatherClient(this)), m_city(new QLineEdit(this)),
      m_title(new QLabel(this)), m_details(new QLabel(this)), m_status(new QLabel(this)),
      m_cancel(new QPushButton(tr("Отмена"), this))
{
    setWindowTitle(tr("TaskTrackerDemo: погода"));
    resize(650, 310);
    auto *layout = new QVBoxLayout(this);
    auto *toolbar = new QHBoxLayout;
    auto *fetchButton = new QPushButton(tr("Получить погоду"), this);
    auto *cacheButton = new QPushButton(tr("Показать из кэша"), this);
    m_city->setObjectName("weatherCity");
    m_city->setPlaceholderText(tr("Город"));
    InputValidation::line(m_city, 100);
    m_city->setText(QSettings().value("weather/lastCity", QStringLiteral("Москва")).toString());
    toolbar->addWidget(m_city, 1);
    toolbar->addWidget(fetchButton);
    toolbar->addWidget(cacheButton);
    toolbar->addWidget(m_cancel);
    layout->addLayout(toolbar);
    m_title->setText(tr("Выберите город и получите погоду"));
    m_title->setStyleSheet("font-weight: bold; font-size: 19px;");
    m_status->setObjectName("weatherStatus");
    for (auto *label : {m_title, m_details, m_status}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        layout->addWidget(label);
    }
    layout->addStretch();
    auto *source = new QLabel(tr("Источник: <a href=\"https://open-meteo.com/\">Open-Meteo</a> (CC BY 4.0)"), this);
    source->setOpenExternalLinks(true);
    layout->addWidget(source);
    fetchButton->setAutoDefault(false);
    cacheButton->setAutoDefault(false);
    m_cancel->setAutoDefault(false);
    m_cancel->setEnabled(false);

    connect(fetchButton, &QPushButton::clicked, this, &TrackerWeather::fetch);
    connect(m_city, &QLineEdit::returnPressed, this, &TrackerWeather::fetch);
    connect(cacheButton, &QPushButton::clicked, this, &TrackerWeather::showCached);
    connect(m_cancel, &QPushButton::clicked, this, [this] {
        m_client->cancel();
        setLoading(false);
        m_status->setText(tr("Запрос отменён."));
    });
    connect(m_client, &WeatherClient::stageChanged, this, [this](const QString &stage) {
        m_status->setText(stage);
    });
    connect(m_client, &WeatherClient::weatherReceived, this, [this](const WeatherData &data, bool) {
        setLoading(false);
        showWeather(data, tr("сеть"), QDateTime::currentDateTime());
    });
    connect(m_client, &WeatherClient::errorOccurred, this, &TrackerWeather::showError);
}

void TrackerWeather::setLoading(bool loading) { m_cancel->setEnabled(loading); }

void TrackerWeather::fetch()
{
    const auto city = m_city->text().trimmed();
    if (!InputValidation::required(m_city) || city.size() < 2) {
        qWarning() << "[VALIDATION] Некорректное название города";
        m_status->setText(tr("Введите название города, минимум два символа."));
        return;
    }
    m_requested = city;
    QSettings().setValue("weather/lastCity", city);
    m_client->cancel();
    WeatherData data;
    QDateTime stamp;
    if (m_client->loadFromCache(city, &data, nullptr, &stamp)) {
        setLoading(false);
        showWeather(data, tr("из кэша (младше часа)"), stamp);
        return;
    }
    setLoading(true);
    m_client->requestWeather(city);
}

void TrackerWeather::showCached()
{
    if (!InputValidation::required(m_city) || m_city->text().trimmed().size() < 2) {
        qWarning() << "[VALIDATION] Некорректный город для кэша";
        m_status->setText(tr("Введите название города, минимум два символа."));
        return;
    }
    m_client->cancel();
    setLoading(false);
    WeatherData data;
    QDateTime stamp;
    QString error;
    if (m_client->loadFromCache(m_city->text().trimmed(), &data, &error, &stamp)) {
        showWeather(data, tr("из кэша"), stamp);
    } else {
        m_title->setText(tr("Данные не найдены"));
        m_details->clear();
        m_status->setText(error);
    }
}

void TrackerWeather::showError(const QString &message)
{
    setLoading(false);
    WeatherData data;
    QDateTime stamp;
    QString error;
    if (m_client->loadFromCache(m_requested, &data, &error, &stamp, true)) {
        const bool stale = stamp.secsTo(QDateTime::currentDateTimeUtc()) >= WeatherClient::maxCacheAgeSeconds;
        showWeather(data, stale ? tr("из кэша (устаревшие данные)") : tr("из кэша после ошибки"), stamp);
        m_status->setText(message + QStringLiteral("\n") + m_status->text());
    } else {
        m_title->setText(tr("Не удалось получить погоду"));
        m_details->clear();
        m_status->setText(message + (error.isEmpty() ? QString() : QStringLiteral("\n") + error));
    }
}

void TrackerWeather::showWeather(const WeatherData &data, const QString &source, const QDateTime &received)
{
    const QLocale loc;
    m_title->setText(tr("%1: %2 °C").arg(data.city, loc.toString(data.temperature, 'f', 1)));
    m_details->setText(tr("%1\nВлажность: %2 %\nОщущается как: %3 °C\nВетер: %4 м/с")
        .arg(data.description).arg(data.humidity).arg(loc.toString(data.feelsLike, 'f', 1))
        .arg(loc.toString(data.windSpeed, 'f', 1)));
    const QString stamp = received.isValid() ? received.toLocalTime().toString("dd.MM.yyyy HH:mm")
                                             : tr("неизвестно");
    m_status->setText(tr("Источник: %1. Получено: %2.").arg(source, stamp));
}

void TrackerWeather::closeEvent(QCloseEvent *event)
{
    m_client->cancel();
    setLoading(false);
    QDialog::closeEvent(event);
}
