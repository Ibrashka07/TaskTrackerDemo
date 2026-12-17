#include "taskdownload.h"
#include <QTimer>
#include <QNetworkRequest>

namespace { constexpr qsizetype maxBytes = 1024 * 1024; }

TaskDownload::TaskDownload(QObject *parent)
    : QObject(parent), m_timeout(new QTimer(this))
{
    m_timeout->setSingleShot(true);
    connect(m_timeout, &QTimer::timeout, this, [this] { cancel(tr("Сервер не ответил за 15 секунд.")); });
}

QUrl TaskDownload::validUrl(const QString &address)
{
    const auto url = QUrl(address.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme() != QLatin1String("https") || url.host().isEmpty()
        || !url.userInfo().isEmpty() || url.hasFragment())
        return {};
    return url;
}

bool TaskDownload::start(const QString &address)
{
    if (m_reply) return false;
    const auto url = validUrl(address);
    if (url.isEmpty()) {
        emit failed(tr("Укажите правильный HTTPS-адрес файла без имени пользователя, пароля и фрагмента."));
        return false;
    }
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    m_data.clear();
    m_error.clear();
    m_reply = m_manager.get(request);
    m_reply->setReadBufferSize(64 * 1024);
    connect(m_reply, &QNetworkReply::readyRead, this, &TaskDownload::readChunk);
    connect(m_reply, &QNetworkReply::finished, this, &TaskDownload::finish);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this] {
        if (m_reply && m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() > maxBytes)
            cancel(tr("Файл больше 1 МиБ."));
    });
    m_timeout->start(15000);
    emit activeChanged(true);
    return true;
}

void TaskDownload::cancel(const QString &reason)
{
    if (!m_reply || !m_error.isEmpty()) return;
    m_error = reason;
    if (m_reply->isRunning()) m_reply->abort();
}

void TaskDownload::readChunk()
{
    if (!m_reply || !m_error.isEmpty()) return;
    const auto chunk = m_reply->read(maxBytes - m_data.size() + 1);
    if (m_data.size() + chunk.size() > maxBytes) {
        cancel(tr("Файл больше 1 МиБ."));
        return;
    }
    m_data.append(chunk);
}

void TaskDownload::finish()
{
    if (!m_reply) return;
    m_timeout->stop();
    readChunk();
    auto *reply = m_reply.data();
    m_reply.clear();
    reply->deleteLater();
    const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    auto error = m_error;
    if (error.isEmpty() && status >= 300 && status < 400)
        error = tr("Перенаправление не выполнено. Укажите прямой адрес файла.");
    if (error.isEmpty() && (reply->error() != QNetworkReply::NoError || status != 200))
        error = status ? tr("Сервер вернул код %1.").arg(status)
                       : tr("Не удалось установить защищённое соединение с сервером.");
    emit activeChanged(false);
    if (!error.isEmpty()) emit failed(error);
    else emit received(m_data);
}
