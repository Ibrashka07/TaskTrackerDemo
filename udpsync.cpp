#include "udpsync.h"
#include "udpsyncprotocol.h"
#include <QAbstractSocket>
#include <QDebug>
#include <QJsonObject>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QUdpSocket>
#include <QUuid>
UdpSync::UdpSync(QObject *parent) : QObject(parent) {}
UdpSync::~UdpSync() { stop(); }
QStringList UdpSync::localAddresses()
{
    QStringList result;
    const auto entries = QNetworkInterface::allAddresses();
    for (const QHostAddress &address : entries)
    {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback())
            result << address.toString();
    }
    return result;
}
QList<QHostAddress> UdpSync::broadcastTargets()
{
    QList<QHostAddress> targets;
    // Добавляем адрес только один раз и пропускаем пустые адреса.
    const auto addTarget = [&targets](const QHostAddress &address)
    {
        if (!address.isNull() && !targets.contains(address))
            targets.append(address);
    };
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &iface : interfaces)
    {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning))
            continue;
        if (flags & QNetworkInterface::IsLoopBack)
            continue;
        const auto entries = iface.addressEntries();
        for (const QNetworkAddressEntry &entry : entries)
        {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            addTarget(entry.broadcast());
        }
    }
    if (!targets.isEmpty())
        addTarget(QHostAddress::Broadcast);
    return targets;
}
bool UdpSync::start(const QString &name, quint16 chatPort, QString *error)
{
    stop();
    if (!chatPort || chatPort == UdpSyncProtocol::kDiscoveryPort)
    {
        if (error)
            *error = QStringLiteral("Выберите отдельный порт чата, не порт обнаружения %1")
                         .arg(UdpSyncProtocol::kDiscoveryPort);
        return false;
    }
    m_name = name.left(48);
    m_id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_chatSocket = new QUdpSocket(this);
    m_discoverySocket = new QUdpSocket(this);
    connect(m_chatSocket, &QUdpSocket::readyRead, this, &UdpSync::readChatSocket);
    connect(m_discoverySocket, &QUdpSocket::readyRead, this, &UdpSync::readDiscoverySocket);
    connect(
        m_chatSocket, &QUdpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError)
        { emit networkError(QStringLiteral("Ошибка сокета чата: %1").arg(m_chatSocket->errorString())); });
    connect(m_discoverySocket, &QUdpSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError)
            {
                emit networkError(
                    QStringLiteral("Ошибка сокета обнаружения: %1").arg(m_discoverySocket->errorString()));
            });
    // Личный порт занимается монопольно: занятый порт должен дать отказ.
    if (!m_chatSocket->bind(QHostAddress::AnyIPv4, chatPort, QUdpSocket::DontShareAddress))
    {
        if (error)
            *error = QStringLiteral("Порт %1 занят или недоступен: %2")
                         .arg(chatPort)
                         .arg(m_chatSocket->errorString());
        stop();
        return false;
    }
    // Порт обнаружения общий, поэтому привязка разделяемая.
    if (!m_discoverySocket->bind(QHostAddress::AnyIPv4, UdpSyncProtocol::kDiscoveryPort,
                                 QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
    {
        if (error)
            *error = QStringLiteral("Не удалось открыть порт обнаружения %1: %2")
                         .arg(UdpSyncProtocol::kDiscoveryPort)
                         .arg(m_discoverySocket->errorString());
        stop();
        return false;
    }
    m_chatPort = m_chatSocket->localPort();
    emit logLine(QStringLiteral("[BIND] чат на порту %1, обнаружение на порту %2")
                     .arg(chatPort)
                     .arg(UdpSyncProtocol::kDiscoveryPort));
    discover();
    return true;
}
void UdpSync::stop()
{
    if (m_chatSocket)
        sendBye();
    if (m_chatSocket)
    {
        m_chatSocket->close();
        m_chatSocket->deleteLater();
        m_chatSocket = nullptr;
    }
    if (m_discoverySocket)
    {
        m_discoverySocket->close();
        m_discoverySocket->deleteLater();
        m_discoverySocket = nullptr;
    }
    m_chatPort = 0;
    m_knownPeers.clear();
}
bool UdpSync::isRunning() const
{
    return m_chatSocket && m_chatSocket->state() == QAbstractSocket::BoundState;
}
bool UdpSync::send(const QJsonObject &packet, const QHostAddress &address, quint16 port)
{
    if (!m_chatSocket)
    {
        emit networkError(QStringLiteral("Сокет не создан: сначала запустите сеть"));
        return false;
    }
    const QByteArray datagram = UdpSyncProtocol::encode(packet);
    if (datagram.size() > UdpSyncProtocol::kMaxDatagramSize)
    {
        emit networkError(QStringLiteral("Пакет размером %1 байт превышает лимит %2 байт")
                              .arg(datagram.size())
                              .arg(UdpSyncProtocol::kMaxDatagramSize));
        return false;
    }
    const qint64 written = m_chatSocket->writeDatagram(datagram, address, port);
    if (written != datagram.size())
    {
        emit networkError(QStringLiteral("Отправка на %1:%2 не выполнена: %3")
                              .arg(address.toString())
                              .arg(port)
                              .arg(m_chatSocket->errorString()));
        return false;
    }
    return true;
}
void UdpSync::announceLocally(const QJsonObject &packet)
{
    // Один адрес на том же Mac, только два известных демонстрационных порта.
    // Это не зависит от того, как ОС распределяет общий UDP-порт на loopback.
    for (quint16 port : {UdpSyncProtocol::kDefaultChatPort, UdpSyncProtocol::kSecondChatPort})
        if (port != m_chatPort)
            send(packet, QHostAddress::LocalHost, port);
}
void UdpSync::discover()
{
    if (!isRunning())
        return;
    QJsonObject packet;
    packet[QStringLiteral("type")] = QStringLiteral("hello");
    packet[QStringLiteral("id")] = m_id;
    packet[QStringLiteral("name")] = m_name;
    packet[QStringLiteral("port")] = int(m_chatPort);
    const auto targets = broadcastTargets();
    for (const QHostAddress &address : targets)
        send(packet, address, UdpSyncProtocol::kDiscoveryPort);
    announceLocally(packet);
    if (targets.isEmpty())
        emit networkError(
            QStringLiteral("Нет активной локальной IPv4-сети: доступен только тест на одном компьютере"));
    emit logLine(QStringLiteral("[DISCOVER] broadcast: %1 адресов; локальная проверка").arg(targets.size()));
}
void UdpSync::sendBye()
{
    if (!isRunning())
        return;
    QJsonObject packet;
    packet[QStringLiteral("type")] = QStringLiteral("bye");
    packet[QStringLiteral("id")] = m_id;
    packet[QStringLiteral("name")] = m_name;
    const auto targets = broadcastTargets();
    for (const QHostAddress &address : targets)
        send(packet, address, UdpSyncProtocol::kDiscoveryPort);
    announceLocally(packet);
    emit logLine(QStringLiteral("[BYE] отправлено прощание"));
}
QString UdpSync::sendMessage(const QHostAddress &address, quint16 port, const QString &text, bool requestAck,
                             QString *error)
{
    if (!isRunning())
    {
        if (error)
            *error = QStringLiteral("Сеть не запущена");
        return QString();
    }
    if (address.protocol() != QAbstractSocket::IPv4Protocol || address == QHostAddress::AnyIPv4 ||
        address == QHostAddress::Broadcast || address.isMulticast() || port == 0)
    {
        if (error)
            *error = QStringLiteral("Нужен IPv4-адрес участника и ненулевой порт чата");
        return QString();
    }
    if (text.trimmed().isEmpty())
    {
        if (error)
            *error = QStringLiteral("Пустое сообщение не отправляется");
        return QString();
    }
    const QString messageId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonObject packet;
    packet[QStringLiteral("type")] = QStringLiteral("msg");
    packet[QStringLiteral("id")] = m_id;
    packet[QStringLiteral("name")] = m_name;
    packet[QStringLiteral("port")] = int(m_chatPort);
    packet[QStringLiteral("msgId")] = messageId;
    packet[QStringLiteral("text")] = text;
    packet[QStringLiteral("ack")] = requestAck;
    if (!send(packet, address, port))
    {
        if (error)
            *error = QStringLiteral("Сообщение не отправлено, подробности в журнале");
        return QString();
    }
    emit logLine(QStringLiteral("[SEND] %1:%2, %3 байт, код %4")
                     .arg(address.toString())
                     .arg(port)
                     .arg(UdpSyncProtocol::encode(packet).size())
                     .arg(messageId.left(8)));
    return messageId;
}
void UdpSync::readChatSocket() { readSocket(m_chatSocket); }
void UdpSync::readDiscoverySocket() { readSocket(m_discoverySocket); }
void UdpSync::readSocket(QUdpSocket *socket)
{
    if (!socket)
        return;
    // Один сигнал готовности может означать несколько датаграмм.
    while (socket->hasPendingDatagrams())
    {
        QByteArray buffer(int(socket->pendingDatagramSize()), Qt::Uninitialized);
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 read = socket->readDatagram(buffer.data(), buffer.size(), &sender, &senderPort);
        if (read < 0)
        {
            emit networkError(QStringLiteral("Приём не удался: %1").arg(socket->errorString()));
            break;
        }
        buffer.resize(int(read));
        QJsonObject packet;
        QString parseProblem;
        if (!UdpSyncProtocol::decode(buffer, &packet, &parseProblem))
        {
            emit logLine(QStringLiteral("[DROP] от %1: %2").arg(sender.toString(), parseProblem));
            continue;
        }
        handlePacket(packet, sender, senderPort);
    }
}
void UdpSync::handlePacket(const QJsonObject &packet, const QHostAddress &sender, quint16 senderPort)
{
    const QString senderId = packet.value(QStringLiteral("id")).toString();
    if (senderId.isEmpty() || senderId == m_id)
        return; // собственные широковещательные пакеты игнорируем
    const QString type = packet.value(QStringLiteral("type")).toString();
    const QString senderName = packet.value(QStringLiteral("name")).toString();
    // Порт чата берём из пакета; если поля нет, используем порт источника датаграммы.
    const int declaredPort = packet.value(QStringLiteral("port")).toInt(0);
    if (declaredPort != 0 && declaredPort != senderPort)
        return;
    const quint16 senderChatPort = senderPort;
    if (type == QLatin1String("hello"))
    {
        if (!m_knownPeers.contains(senderId)) {
            m_knownPeers.insert(senderId);
            emit peerDiscovered(sender);
        }
        emit peerFound(senderId, senderName, sender, senderChatPort);
        emit logLine(
            QStringLiteral("[HELLO] %1 (%2:%3)").arg(senderName, sender.toString()).arg(senderChatPort));
        QJsonObject answer;
        answer[QStringLiteral("type")] = QStringLiteral("hello_ack");
        answer[QStringLiteral("id")] = m_id;
        answer[QStringLiteral("name")] = m_name;
        answer[QStringLiteral("port")] = int(m_chatPort);
        send(answer, sender, senderChatPort);
        return;
    }
    if (type == QLatin1String("hello_ack"))
    {
        if (!m_knownPeers.contains(senderId)) {
            m_knownPeers.insert(senderId);
            emit peerDiscovered(sender);
        }
        emit peerFound(senderId, senderName, sender, senderChatPort);
        emit logLine(
            QStringLiteral("[HELLO_ACK] %1 (%2:%3)").arg(senderName, sender.toString()).arg(senderChatPort));
        return;
    }
    if (type == QLatin1String("msg"))
    {
        const QString messageId = packet.value(QStringLiteral("msgId")).toString();
        emit messageReceived(packet.value(QStringLiteral("text")).toString());
        emit chatMessageReceived(senderName, packet.value(QStringLiteral("text")).toString(), sender,
                             senderChatPort, messageId);
        emit logLine(QStringLiteral("[RECV] от %1, код %2").arg(senderName, messageId.left(8)));
        if (packet.value(QStringLiteral("ack")).toBool())
        {
            QJsonObject confirmation;
            confirmation[QStringLiteral("type")] = QStringLiteral("ack");
            confirmation[QStringLiteral("id")] = m_id;
            confirmation[QStringLiteral("ackFor")] = messageId;
            send(confirmation, sender, senderChatPort);
        }
        return;
    }
    if (type == QLatin1String("ack"))
    {
        const QString messageId = packet.value(QStringLiteral("ackFor")).toString();
        emit deliveryConfirmed(messageId);
        emit logLine(QStringLiteral("[ACK] подтверждена доставка, код %1").arg(messageId.left(8)));
        return;
    }
    if (type == QLatin1String("bye"))
    {
        m_knownPeers.remove(senderId);
        emit peerLeft(senderId, senderName);
        emit logLine(QStringLiteral("[BYE] %1 покинул сеть").arg(senderName));
        return;
    }
    emit logLine(QStringLiteral("[DROP] неизвестный тип пакета: %1").arg(type));
}
