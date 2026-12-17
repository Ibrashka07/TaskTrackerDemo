#ifndef UDPSYNCWINDOW_H
#define UDPSYNCWINDOW_H

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QWidget>

class UdpSync;
class QLineEdit;
class QSpinBox;
class QPushButton;
class QCheckBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QTextBrowser;
class QTimer;
class QToolButton;

class UdpSyncWindow : public QWidget
{
    Q_OBJECT
public:
    explicit UdpSyncWindow(QWidget *parent = nullptr);
    ~UdpSyncWindow() override;
    void autoStart();
    void shutdown();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void startNetwork();
    void stopNetwork();
    void sendText();
    void selectPeer();
    void checkPendingAcks();
    void onMessageReceived(const QString &fromName, const QString &text, const QHostAddress &sender,
                           quint16 senderPort, const QString &messageId);
    void onPeerFound(const QString &id, const QString &name, const QHostAddress &address, quint16 port);
    void onPeerLeft(const QString &id, const QString &name);
    void onDeliveryConfirmed(const QString &messageId);

private:
    enum class Delivery { Incoming, Waiting, Delivered, Unconfirmed, NoAck };
    struct Message {
        QString id;
        QString text;
        QDateTime at;
        Delivery delivery;
    };
    struct Peer {
        QString name;
        QHostAddress address;
        quint16 port = 0;
        QListWidgetItem *item = nullptr;
        bool online = false;
        bool manual = false;
        int unread = 0;
        QList<Message> messages;
    };
    struct Pending {
        QString peerKey;
        qint64 started;
    };

    void setupUi();
    void log(const QString &line);
    void setRunningUi(bool running);
    void refreshComposer();
    void refreshPeerList();
    void openManualPeer();
    QString ensurePeer(const QString &name, const QHostAddress &address, quint16 port);
    static QString endpointKey(const QHostAddress &address, quint16 port);
    void appendMessage(const QString &peerKey, Message message);
    void updateDelivery(const QString &id, Delivery result);
    void renderConversation(bool jumpToEnd = false);
    void setTransportError();

    UdpSync *m_chat = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QLabel *m_addressLabel = nullptr;
    QLabel *m_localName = nullptr;
    QLabel *m_peerHint = nullptr;
    QLabel *m_conversationTitle = nullptr;
    QLabel *m_conversationDetails = nullptr;
    QLabel *m_emptyConversation = nullptr;
    QTextBrowser *m_conversation = nullptr;
    QListWidget *m_peers = nullptr;
    QPushButton *m_discoverBtn = nullptr;
    QLineEdit *m_targetAddress = nullptr;
    QSpinBox *m_targetPort = nullptr;
    QPushButton *m_openManualBtn = nullptr;
    QLineEdit *m_messageEdit = nullptr;
    QPushButton *m_sendBtn = nullptr;
    QCheckBox *m_ackCheck = nullptr;
    QLabel *m_status = nullptr;
    QPlainTextEdit *m_log = nullptr;
    QWidget *m_connectionPanel = nullptr;
    QToolButton *m_settingsToggle = nullptr;
    QHash<QString, Peer> m_peersByKey;
    QHash<QString, QString> m_endpointById;
    QHash<QString, QString> m_keyByEndpoint;
    QHash<QString, Pending> m_pendingAcks;
    QString m_selectedKey;
    QElapsedTimer m_clock;
    QTimer *m_ackTimer = nullptr;
};

#endif
