#ifndef UDPSYNC_PROTOCOL_H
#define UDPSYNC_PROTOCOL_H
#include <QByteArray>
#include <QJsonObject>
#include <QString>
// Одна датаграмма = одно JSON-сообщение прикладного протокола.
namespace UdpSyncProtocol
{
constexpr quint16 kDefaultChatPort = 45554; // личный порт первого экземпляра
constexpr quint16 kSecondChatPort = 45555;
constexpr quint16 kDiscoveryPort = 45556; // общий порт обнаружения
constexpr int kMaxDatagramSize = 1400;    // запас против фрагментации при MTU 1500
QByteArray encode(const QJsonObject &packet);
bool decode(const QByteArray &datagram, QJsonObject *packet, QString *error);
} // namespace UdpSyncProtocol
#endif // UDPSYNC_PROTOCOL_H
