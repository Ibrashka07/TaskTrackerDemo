#ifndef TRACKERWEATHER_H
#define TRACKERWEATHER_H
#include <QDialog>
#include <QDateTime>

class WeatherClient;
class QLineEdit;
class QLabel;
class QPushButton;
class QCloseEvent;
struct WeatherData;

class TrackerWeather : public QDialog
{
public:
    explicit TrackerWeather(QWidget *parent = nullptr);
protected:
    void closeEvent(QCloseEvent *event) override;
private:
    void fetch();
    void showCached();
    void showWeather(const WeatherData &data, const QString &source, const QDateTime &received);
    void showError(const QString &message);
    void setLoading(bool loading);

    WeatherClient *m_client;
    QLineEdit *m_city;
    QLabel *m_title;
    QLabel *m_details;
    QLabel *m_status;
    QPushButton *m_cancel;
    QString m_requested;
};
#endif
