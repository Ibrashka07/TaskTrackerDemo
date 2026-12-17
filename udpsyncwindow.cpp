#include "udpsyncwindow.h"
#include "inputvalidation.h"
#include "udpsyncprotocol.h"
#include "udpsync.h"
#include <QCheckBox>
#include <QCloseEvent>
#include <QDateTime>
#include <QDebug>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>
UdpSyncWindow::UdpSyncWindow(QWidget *parent) : QWidget(parent)
{
    setWindowFlag(Qt::Window);
    setupUi();
    m_chat = new UdpSync(this);
    connect(m_chat, &UdpSync::chatMessageReceived, this, &UdpSyncWindow::onMessageReceived);
    connect(m_chat, &UdpSync::peerFound, this, &UdpSyncWindow::onPeerFound);
    connect(m_chat, &UdpSync::peerLeft, this, &UdpSyncWindow::onPeerLeft);
    connect(m_chat, &UdpSync::deliveryConfirmed, this, &UdpSyncWindow::onDeliveryConfirmed);
    connect(m_chat, &UdpSync::networkError, this,
            [this](const QString &message)
            {
                log(QStringLiteral("[ERROR] %1").arg(message));
                if (m_status)
                    m_status->setText(message);
            });
    connect(m_chat, &UdpSync::logLine, this, [this](const QString &line) { log(line); });
    m_ackTimer = new QTimer(this);
    m_ackTimer->setInterval(1000);
    connect(m_ackTimer, &QTimer::timeout, this, &UdpSyncWindow::checkPendingAcks);
    m_addressLabel->setText(
        QStringLiteral("Локальные адреса: %1").arg(UdpSync::localAddresses().join(QStringLiteral(", "))));
    setRunningUi(false);
    log(QStringLiteral("[INIT] укажите имя и порт, затем запустите сеть"));
}
UdpSyncWindow::~UdpSyncWindow()
{
    m_chat->stop();
}

void UdpSyncWindow::autoStart()
{
    if (m_chat->isRunning())
        return;
    QString error;
    for (const auto port : {UdpSyncProtocol::kDefaultChatPort, UdpSyncProtocol::kSecondChatPort}) {
        m_portSpin->setValue(port);
        m_nameEdit->setText(tr("Трекер %1").arg(port));
        if (m_chat->start(m_nameEdit->text(), port, &error)) {
            setRunningUi(true);
            m_ackTimer->start();
            return;
        }
    }
    m_status->setText(error);
    log(QStringLiteral("[ERROR] %1").arg(error));
}

void UdpSyncWindow::shutdown()
{
    if (m_chat->isRunning())
        stopNetwork();
}
void UdpSyncWindow::setupUi()
{
    setWindowTitle(QStringLiteral("TaskTrackerDemo — локальный UDP-чат"));
    resize(1000, 700);
    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(12, 12, 12, 12);
    m_rootLayout->setSpacing(8);
    auto *settingsRow = new QHBoxLayout();
    m_nameEdit = new QLineEdit(this);
    InputValidation::line(m_nameEdit, 64);
    m_nameEdit->setPlaceholderText(QStringLiteral("Ваше имя"));
    m_nameEdit->setText(QStringLiteral("Пользователь"));
    m_portSpin = new QSpinBox(this);
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(UdpSyncProtocol::kDefaultChatPort);
    m_startBtn = new QPushButton(QStringLiteral("Запустить"), this);
    m_stopBtn = new QPushButton(QStringLiteral("Остановить"), this);
    settingsRow->addWidget(new QLabel(QStringLiteral("Имя:"), this));
    settingsRow->addWidget(m_nameEdit, 1);
    settingsRow->addWidget(new QLabel(QStringLiteral("Порт чата:"), this));
    settingsRow->addWidget(m_portSpin);
    settingsRow->addWidget(m_startBtn);
    settingsRow->addWidget(m_stopBtn);
    m_rootLayout->addLayout(settingsRow);
    m_addressLabel = new QLabel(this);
    m_addressLabel->setWordWrap(true);
    m_rootLayout->addWidget(m_addressLabel);
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    m_incoming = new QPlainTextEdit(this);
    m_incoming->setReadOnly(true);
    m_incoming->setPlaceholderText(QStringLiteral("Входящие сообщения"));
    splitter->addWidget(m_incoming);
    m_outgoing = new QPlainTextEdit(this);
    m_outgoing->setReadOnly(true);
    m_outgoing->setPlaceholderText(QStringLiteral("Отправленные сообщения"));
    splitter->addWidget(m_outgoing);
    auto *peerPanel = new QWidget(this);
    auto *peerLayout = new QVBoxLayout(peerPanel);
    peerLayout->setContentsMargins(0, 0, 0, 0);
    peerLayout->addWidget(new QLabel(QStringLiteral("Соседи в сети"), peerPanel));
    m_peers = new QListWidget(peerPanel);
    peerLayout->addWidget(m_peers, 1);
    m_discoverBtn = new QPushButton(QStringLiteral("Найти соседей"), peerPanel);
    peerLayout->addWidget(m_discoverBtn);
    splitter->addWidget(peerPanel);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 2);
    splitter->setStretchFactor(2, 1);
    m_rootLayout->addWidget(splitter, 1);
    auto *targetRow = new QHBoxLayout();
    m_targetAddress = new QLineEdit(this);
    m_targetAddress->setMaxLength(128);
    m_targetAddress->setValidator(new InputValidation::Address(m_targetAddress));
    m_targetAddress->setPlaceholderText(QStringLiteral("IP адресата"));
    m_targetPort = new QSpinBox(this);
    m_targetPort->setRange(1024, 65535);
    m_targetPort->setValue(UdpSyncProtocol::kDefaultChatPort);
    m_ackCheck = new QCheckBox(QStringLiteral("Подтверждать доставку"), this);
    m_ackCheck->setChecked(true);
    targetRow->addWidget(new QLabel(QStringLiteral("Адресат:"), this));
    targetRow->addWidget(m_targetAddress, 1);
    targetRow->addWidget(new QLabel(QStringLiteral("Порт:"), this));
    targetRow->addWidget(m_targetPort);
    targetRow->addWidget(m_ackCheck);
    m_rootLayout->addLayout(targetRow);
    auto *sendRow = new QHBoxLayout();
    m_messageEdit = new QLineEdit(this);
    InputValidation::line(m_messageEdit, 4000);
    m_messageEdit->setPlaceholderText(QStringLiteral("Текст сообщения"));
    m_sendBtn = new QPushButton(QStringLiteral("Отправить"), this);
    sendRow->addWidget(m_messageEdit, 1);
    sendRow->addWidget(m_sendBtn);
    m_rootLayout->addLayout(sendRow);
    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_rootLayout->addWidget(m_status);
    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(150);
    m_rootLayout->addWidget(m_log);
    connect(m_startBtn, &QPushButton::clicked, this, &UdpSyncWindow::startNetwork);
    connect(m_stopBtn, &QPushButton::clicked, this, &UdpSyncWindow::stopNetwork);
    connect(m_discoverBtn, &QPushButton::clicked, this, &UdpSyncWindow::discoverPeers);
    connect(m_sendBtn, &QPushButton::clicked, this, &UdpSyncWindow::sendText);
    connect(m_messageEdit, &QLineEdit::returnPressed, this, &UdpSyncWindow::sendText);
    connect(m_peers, &QListWidget::itemSelectionChanged, this, &UdpSyncWindow::selectPeer);
}
void UdpSyncWindow::log(const QString &line)
{
    const QString stamped =
        QStringLiteral("%1 %2").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), line);
    if (m_log)
        m_log->appendPlainText(stamped);
    qDebug().noquote() << stamped;
}
void UdpSyncWindow::setRunningUi(bool running)
{
    m_startBtn->setEnabled(!running);
    m_stopBtn->setEnabled(running);
    m_nameEdit->setEnabled(!running);
    m_portSpin->setEnabled(!running);
    m_sendBtn->setEnabled(running);
    m_discoverBtn->setEnabled(running);
    m_status->setText(running ? (UdpSync::localAddresses().isEmpty()
            ? tr("Нет локальной IPv4-сети; порт %1, доступен тест на одном Mac").arg(m_chat->chatPort())
            : tr("Сеть запущена, порт %1").arg(m_chat->chatPort()))
                              : QStringLiteral("Сеть остановлена"));
}
void UdpSyncWindow::startNetwork()
{
    const QString name = m_nameEdit->text().trimmed();
    if (!InputValidation::required(m_nameEdit))
    {
        QMessageBox::warning(this, QStringLiteral("Имя"), QStringLiteral("Укажите имя пользователя"));
        return;
    }
    QString problem;
    if (!m_chat->start(name, quint16(m_portSpin->value()), &problem))
    {
        log(QStringLiteral("[ERROR] %1").arg(problem));
        QMessageBox::warning(this, QStringLiteral("Запуск сети"), problem);
        setRunningUi(false);
        return;
    }
    setRunningUi(true);
    m_ackTimer->start();
}
void UdpSyncWindow::stopNetwork()
{
    m_chat->stop();
    m_ackTimer->stop();
    m_pendingAcks.clear();
    m_peerById.clear();
    m_peers->clear();
    setRunningUi(false);
    log(QStringLiteral("[STOP] сокеты закрыты"));
}
void UdpSyncWindow::discoverPeers() { m_chat->discover(); }
void UdpSyncWindow::selectPeer()
{
    const auto items = m_peers->selectedItems();
    if (items.isEmpty())
        return;
    const QString id = items.first()->data(Qt::UserRole).toString();
    const auto it = m_peerById.constFind(id);
    if (it == m_peerById.constEnd())
        return;
    m_targetAddress->setText(it->address.toString());
    m_targetPort->setValue(it->port);
}
void UdpSyncWindow::sendText()
{
    if (!m_chat->isRunning())
    {
        QMessageBox::warning(this, QStringLiteral("Сеть"), QStringLiteral("Сначала запустите сеть"));
        return;
    }
    QHostAddress address;
    if (!m_targetAddress->hasAcceptableInput() || !address.setAddress(m_targetAddress->text().trimmed()))
    {
        QMessageBox::warning(this, QStringLiteral("Адрес"), QStringLiteral("Неверный IP-адрес получателя"));
        return;
    }
    if (!InputValidation::required(m_messageEdit)) {
        qWarning() << "[VALIDATION] Пустое сообщение UDP";
        m_status->setText(tr("Введите текст сообщения."));
        return;
    }
    const QString text = m_messageEdit->text();
    QString problem;
    const QString messageId =
        m_chat->sendMessage(address, quint16(m_targetPort->value()), text, m_ackCheck->isChecked(), &problem);
    if (messageId.isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("Отправка"), problem);
        return;
    }
    m_outgoing->appendPlainText(
        QStringLiteral("%1 → %2:%3 %4")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")), address.toString())
            .arg(m_targetPort->value())
            .arg(text));
    m_messageEdit->clear();
    if (m_ackCheck->isChecked())
    {
        m_pendingAcks.insert(messageId, QDateTime::currentMSecsSinceEpoch());
        m_outgoing->appendPlainText(QStringLiteral(" ожидание подтверждения…"));
    }
}
void UdpSyncWindow::onMessageReceived(const QString &fromName, const QString &text, const QHostAddress &sender,
                                   quint16 senderPort, const QString &messageId)
{
    Q_UNUSED(messageId)
    m_incoming->appendPlainText(QStringLiteral("%1 ← %2 (%3:%4) %5")
                                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")),
                                         fromName, sender.toString())
                                    .arg(senderPort)
                                    .arg(text));
}
void UdpSyncWindow::onPeerFound(const QString &id, const QString &name, const QHostAddress &address,
                             quint16 port)
{
    const bool known = m_peerById.contains(id);
    m_peerById.insert(id, Peer{name, address, port});
    if (!known)
    {
        auto *item = new QListWidgetItem(QStringLiteral("%1 – %2:%3").arg(name, address.toString()).arg(port),
                                         m_peers);
        item->setData(Qt::UserRole, id);
        log(QStringLiteral("[PEER] обнаружен %1").arg(name));
    }
}
void UdpSyncWindow::onPeerLeft(const QString &id, const QString &name)
{
    m_peerById.remove(id);
    for (int i = 0; i < m_peers->count(); ++i)
    {
        if (m_peers->item(i)->data(Qt::UserRole).toString() == id)
        {
            delete m_peers->takeItem(i);
            break;
        }
    }
    log(QStringLiteral("[PEER] %1 вышел из сети").arg(name));
}
void UdpSyncWindow::onDeliveryConfirmed(const QString &messageId)
{
    if (m_pendingAcks.remove(messageId) > 0)
        m_outgoing->appendPlainText(QStringLiteral(" доставлено"));
}
void UdpSyncWindow::checkPendingAcks()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QList<QString> expired;
    for (auto it = m_pendingAcks.constBegin(); it != m_pendingAcks.constEnd(); ++it)
    {
        if (now - it.value() > 3000)
            expired << it.key();
    }
    for (const QString &id : expired)
    {
        m_pendingAcks.remove(id);
        m_outgoing->appendPlainText(QStringLiteral(" не доставлено: подтверждение не получено"));
        log(QStringLiteral("[TIMEOUT] нет подтверждения по сообщению %1").arg(id.left(8)));
    }
}
void UdpSyncWindow::closeEvent(QCloseEvent *event)
{
    // Закрытие окна чата скрывает его; при завершении трекера shutdown закроет сокеты.
    hide();
    event->accept();
}
