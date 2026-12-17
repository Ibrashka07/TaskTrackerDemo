#include "udpsyncwindow.h"
#include "inputvalidation.h"
#include "udpsync.h"
#include "udpsyncprotocol.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDebug>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <utility>

namespace {
constexpr int maxConversations = 80;
constexpr int maxMessages = 300;

QString displayText(const QString &input, int limit)
{
    // Messages are text, never markup. Drop terminal controls and bidi overrides.
    QString result;
    result.reserve(qMin(input.size(), qsizetype(limit)));
    for (const auto c : input) {
        const auto u = c.unicode();
        if ((c.category() == QChar::Other_Control && c != QLatin1Char('\n') && c != QLatin1Char('\t'))
            || (u >= 0x202a && u <= 0x202e) || (u >= 0x2066 && u <= 0x2069))
            continue;
        result.append(c);
        if (result.size() >= limit) break;
    }
    // A cut must not leave the first half of a surrogate pair in a Qt string.
    if (!result.isEmpty() && result.back().isHighSurrogate()) result.chop(1);
    return result;
}

QLabel *plainLabel(QWidget *parent, const QString &text = {})
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

void makeHeading(QLabel *label, int extraPoints)
{
    auto font = label->font();
    font.setBold(true);
    if (font.pointSize() > 0) font.setPointSize(font.pointSize() + extraPoints);
    else font.setPixelSize(qMax(13, font.pixelSize() + extraPoints + 2));
    label->setFont(font);
}

QColor mix(const QColor &first, const QColor &second, int secondPercent)
{
    const auto channel = [secondPercent](int a, int b) {
        return (a * (100 - secondPercent) + b * secondPercent) / 100;
    };
    return QColor(channel(first.red(), second.red()), channel(first.green(), second.green()),
                  channel(first.blue(), second.blue()));
}

bool validRecipient(const QHostAddress &address)
{
    return address.protocol() == QAbstractSocket::IPv4Protocol
           && address != QHostAddress::AnyIPv4 && address != QHostAddress::Broadcast
           && !address.isMulticast();
}
}

UdpSyncWindow::UdpSyncWindow(QWidget *parent) : QWidget(parent)
{
    setWindowFlag(Qt::Window);
    setupUi();
    m_chat = new UdpSync(this);
    m_chat->setObjectName(QStringLiteral("localChatTransport"));
    connect(m_chat, &UdpSync::chatMessageReceived, this, &UdpSyncWindow::onMessageReceived);
    connect(m_chat, &UdpSync::peerFound, this, &UdpSyncWindow::onPeerFound);
    connect(m_chat, &UdpSync::peerLeft, this, &UdpSyncWindow::onPeerLeft);
    connect(m_chat, &UdpSync::deliveryConfirmed, this, &UdpSyncWindow::onDeliveryConfirmed);
    connect(m_chat, &UdpSync::networkError, this, [this](const QString &message) {
        log(QStringLiteral("[ERROR] %1").arg(message));
    });
    connect(m_chat, &UdpSync::logLine, this, &UdpSyncWindow::log);
    m_clock.start();
    m_ackTimer = new QTimer(this);
    m_ackTimer->setInterval(500);
    connect(m_ackTimer, &QTimer::timeout, this, &UdpSyncWindow::checkPendingAcks);
    setRunningUi(false);
    renderConversation();
}

UdpSyncWindow::~UdpSyncWindow() { m_chat->stop(); }

void UdpSyncWindow::autoStart()
{
    if (m_chat->isRunning()) return;
    QString error;
    for (const auto port : {UdpSyncProtocol::kDefaultChatPort, UdpSyncProtocol::kSecondChatPort}) {
        m_portSpin->setValue(port);
        if (m_chat->start(m_nameEdit->text().trimmed(), port, &error)) {
            setRunningUi(true);
            m_ackTimer->start();
            return;
        }
    }
    log(QStringLiteral("[ERROR] %1").arg(error));
    setTransportError();
}

void UdpSyncWindow::shutdown()
{
    if (m_chat->isRunning()) stopNetwork();
}

void UdpSyncWindow::setupUi()
{
    setWindowTitle(tr("TaskTracker · Локальный чат"));
    resize(860, 590);
    setMinimumSize(680, 460);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 14);
    root->setSpacing(10);

    auto *head = new QHBoxLayout;
    auto *headText = new QVBoxLayout;
    headText->setSpacing(3);
    auto *title = plainLabel(this, tr("Локальный чат"));
    makeHeading(title, 7);
    headText->addWidget(title);
    m_status = plainLabel(this);
    m_status->setObjectName(QStringLiteral("chatConnectionStatus"));
    headText->addWidget(m_status);
    m_localName = plainLabel(this);
    headText->addWidget(m_localName);
    head->addLayout(headText, 1);
    m_settingsToggle = new QToolButton(this);
    m_settingsToggle->setObjectName(QStringLiteral("chatSettingsToggle"));
    m_settingsToggle->setText(tr("Настройки подключения"));
    m_settingsToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_settingsToggle->setArrowType(Qt::RightArrow);
    m_settingsToggle->setCheckable(true);
    head->addWidget(m_settingsToggle, 0, Qt::AlignTop);
    root->addLayout(head);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->setChildrenCollapsible(false);
    auto *sidebar = new QWidget(split);
    sidebar->setMinimumWidth(170);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setSpacing(6);
    sidebarLayout->setContentsMargins(0, 0, 8, 0);
    auto *peersHeading = plainLabel(sidebar, tr("Участники"));
    makeHeading(peersHeading, 1);
    sidebarLayout->addWidget(peersHeading);
    m_peers = new QListWidget(sidebar);
    m_peers->setObjectName(QStringLiteral("chatPeerList"));
    m_peers->setAccessibleName(tr("Участники локального чата"));
    m_peers->setSpacing(4);
    m_peers->setFrameShape(QFrame::NoFrame);
    const auto selectedFill = mix(m_peers->palette().color(QPalette::Base),
                                  m_peers->palette().color(QPalette::Highlight), 21).name();
    m_peers->setStyleSheet(QStringLiteral("QListWidget { padding: 5px; border-radius: 6px; }"
                                         "QListWidget::item { padding: 5px 8px; border-radius: 4px; }"
                                         "QListWidget::item:selected { background: %1; color: palette(text); }")
                               .arg(selectedFill));
    m_peers->setTextElideMode(Qt::ElideRight);
    m_peers->setSortingEnabled(true);
    sidebarLayout->addWidget(m_peers, 1);
    m_peerHint = plainLabel(sidebar);
    sidebarLayout->addWidget(m_peerHint);
    m_discoverBtn = new QPushButton(tr("Обновить список"), sidebar);
    sidebarLayout->addWidget(m_discoverBtn);

    auto *chatPanel = new QWidget(split);
    auto *chatLayout = new QVBoxLayout(chatPanel);
    chatLayout->setSpacing(6);
    chatLayout->setContentsMargins(8, 0, 0, 0);
    m_conversationTitle = plainLabel(chatPanel);
    m_conversationTitle->setObjectName(QStringLiteral("chatConversationTitle"));
    makeHeading(m_conversationTitle, 2);
    chatLayout->addWidget(m_conversationTitle);
    m_conversationDetails = plainLabel(chatPanel);
    chatLayout->addWidget(m_conversationDetails);
    m_conversation = new QTextBrowser(chatPanel);
    m_conversation->setObjectName(QStringLiteral("chatConversation"));
    m_conversation->setAccessibleName(tr("История переписки"));
    m_conversation->setOpenLinks(false);
    m_conversation->setOpenExternalLinks(false);
    m_conversation->setLineWrapMode(QTextEdit::WidgetWidth);
    m_conversation->setFrameShape(QFrame::NoFrame);
    m_conversation->document()->setDocumentMargin(12);
    m_emptyConversation = plainLabel(chatPanel);
    m_emptyConversation->setObjectName(QStringLiteral("chatConversationEmpty"));
    m_emptyConversation->setAlignment(Qt::AlignCenter);
    m_emptyConversation->setFrameShape(QFrame::StyledPanel);
    m_emptyConversation->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    chatLayout->addWidget(m_emptyConversation, 1);
    chatLayout->addWidget(m_conversation, 1);
    auto *composer = new QHBoxLayout;
    m_messageEdit = new QLineEdit(chatPanel);
    m_messageEdit->setObjectName(QStringLiteral("chatComposer"));
    m_messageEdit->setAccessibleName(tr("Сообщение"));
    m_messageEdit->setMinimumHeight(34);
    InputValidation::line(m_messageEdit, 4000);
    m_messageEdit->setPlaceholderText(tr("Напишите сообщение…"));
    m_sendBtn = new QPushButton(tr("Отправить"), chatPanel);
    m_sendBtn->setObjectName(QStringLiteral("chatSend"));
    m_sendBtn->setMinimumHeight(34);
    composer->addWidget(m_messageEdit, 1);
    composer->addWidget(m_sendBtn);
    chatLayout->addLayout(composer);
    split->addWidget(sidebar);
    split->addWidget(chatPanel);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({200, 620});
    root->addWidget(split, 1);

    m_connectionPanel = new QFrame(this);
    m_connectionPanel->setObjectName(QStringLiteral("chatConnectionPanel"));
    static_cast<QFrame *>(m_connectionPanel)->setFrameShape(QFrame::StyledPanel);
    auto *settingsLayout = new QVBoxLayout(m_connectionPanel);
    settingsLayout->setContentsMargins(11, 9, 11, 9);
    auto *me = new QHBoxLayout;
    m_nameEdit = new QLineEdit(m_connectionPanel);
    m_nameEdit->setObjectName(QStringLiteral("chatLocalName"));
    m_nameEdit->setAccessibleName(tr("Ваше имя в чате"));
    InputValidation::line(m_nameEdit, 48);
    const auto suffix = QUuid::createUuid().toString(QUuid::WithoutBraces).left(4).toUpper();
    m_nameEdit->setText(tr("Участник %1").arg(suffix));
    m_portSpin = new QSpinBox(m_connectionPanel);
    m_portSpin->setObjectName(QStringLiteral("chatLocalPort"));
    m_portSpin->setAccessibleName(tr("Ваш порт"));
    m_portSpin->setRange(1024, 65535);
    m_portSpin->setValue(UdpSyncProtocol::kDefaultChatPort);
    m_startBtn = new QPushButton(tr("Подключиться"), m_connectionPanel);
    m_startBtn->setObjectName(QStringLiteral("chatConnect"));
    m_stopBtn = new QPushButton(tr("Отключиться"), m_connectionPanel);
    me->addWidget(plainLabel(m_connectionPanel, tr("Ваше имя:")));
    me->addWidget(m_nameEdit, 1);
    me->addWidget(plainLabel(m_connectionPanel, tr("Порт:")));
    me->addWidget(m_portSpin);
    me->addWidget(m_startBtn);
    me->addWidget(m_stopBtn);
    settingsLayout->addLayout(me);
    m_addressLabel = plainLabel(m_connectionPanel);
    m_addressLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    settingsLayout->addWidget(m_addressLabel);

    auto *manual = new QHBoxLayout;
    m_targetAddress = new QLineEdit(m_connectionPanel);
    m_targetAddress->setObjectName(QStringLiteral("chatManualAddress"));
    m_targetAddress->setAccessibleName(tr("IPv4-адрес участника"));
    m_targetAddress->setMaxLength(128);
    m_targetAddress->setValidator(new InputValidation::Address(m_targetAddress));
    m_targetAddress->setPlaceholderText(tr("IPv4-адрес участника"));
    m_targetPort = new QSpinBox(m_connectionPanel);
    m_targetPort->setAccessibleName(tr("Порт участника"));
    m_targetPort->setRange(1024, 65535);
    m_targetPort->setValue(UdpSyncProtocol::kDefaultChatPort);
    m_openManualBtn = new QPushButton(tr("Открыть диалог"), m_connectionPanel);
    m_openManualBtn->setObjectName(QStringLiteral("chatManualOpen"));
    manual->addWidget(m_targetAddress, 1);
    manual->addWidget(m_targetPort);
    manual->addWidget(m_openManualBtn);
    settingsLayout->addLayout(manual);
    m_ackCheck = new QCheckBox(tr("Запрашивать подтверждение доставки"), m_connectionPanel);
    m_ackCheck->setChecked(true);
    settingsLayout->addWidget(m_ackCheck);
    settingsLayout->addWidget(plainLabel(m_connectionPanel, tr("Журнал подключения")));
    m_log = new QPlainTextEdit(m_connectionPanel);
    m_log->setObjectName(QStringLiteral("chatTechnicalLog"));
    m_log->setAccessibleName(tr("Журнал подключения"));
    m_log->setReadOnly(true);
    m_log->setMaximumHeight(76);
    m_log->setMaximumBlockCount(120);
    settingsLayout->addWidget(m_log);
    root->addWidget(m_connectionPanel);
    m_connectionPanel->hide();

    connect(m_settingsToggle, &QToolButton::toggled, this, [this](bool open) {
        m_connectionPanel->setVisible(open);
        m_settingsToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(m_startBtn, &QPushButton::clicked, this, &UdpSyncWindow::startNetwork);
    connect(m_stopBtn, &QPushButton::clicked, this, &UdpSyncWindow::stopNetwork);
    connect(m_discoverBtn, &QPushButton::clicked, this, [this] {
        m_chat->discover();
        m_status->setText(tr("Поиск участников в локальной сети…"));
    });
    connect(m_openManualBtn, &QPushButton::clicked, this, &UdpSyncWindow::openManualPeer);
    connect(m_sendBtn, &QPushButton::clicked, this, &UdpSyncWindow::sendText);
    connect(m_messageEdit, &QLineEdit::returnPressed, this, &UdpSyncWindow::sendText);
    connect(m_messageEdit, &QLineEdit::textChanged, this, &UdpSyncWindow::refreshComposer);
    connect(m_peers, &QListWidget::itemSelectionChanged, this, &UdpSyncWindow::selectPeer);
}

void UdpSyncWindow::log(const QString &line)
{
    const auto stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    const auto text = QStringLiteral("%1 %2").arg(stamp, displayText(line, 2000));
    m_log->appendPlainText(text);
    qDebug().noquote() << text;
}

void UdpSyncWindow::setRunningUi(bool running)
{
    m_startBtn->setEnabled(!running);
    m_stopBtn->setEnabled(running);
    m_nameEdit->setEnabled(!running);
    m_portSpin->setEnabled(!running);
    m_discoverBtn->setEnabled(running);
    m_openManualBtn->setEnabled(running);
    m_localName->setText(running ? tr("Вы в чате: %1").arg(m_chat->name()) : QString());
    if (running) {
        const auto addresses = UdpSync::localAddresses();
        m_addressLabel->setText(addresses.isEmpty() ? tr("Доступна проверка на одном компьютере (127.0.0.1).")
                                                   : tr("Локальные адреса: %1").arg(addresses.join(QStringLiteral(", "))));
        m_status->setText(tr("Подключено · сообщения в пределах локальной сети"));
    } else {
        m_addressLabel->clear();
        m_status->setText(tr("Нет подключения · откройте настройки, чтобы подключиться"));
    }
    refreshPeerList();
    renderConversation();
}

void UdpSyncWindow::startNetwork()
{
    if (!InputValidation::required(m_nameEdit)) {
        m_status->setText(tr("Укажите имя в настройках подключения."));
        m_nameEdit->setFocus();
        return;
    }
    QString problem;
    if (!m_chat->start(m_nameEdit->text().trimmed(), quint16(m_portSpin->value()), &problem)) {
        log(QStringLiteral("[ERROR] %1").arg(problem));
        setTransportError();
        return;
    }
    setRunningUi(true);
    m_ackTimer->start();
}

void UdpSyncWindow::setTransportError()
{
    setRunningUi(false);
    m_status->setText(tr("Не удалось подключиться · откройте настройки, чтобы проверить порт"));
}

void UdpSyncWindow::stopNetwork()
{
    m_chat->stop();
    m_ackTimer->stop();
    for (const auto &id : m_pendingAcks.keys()) updateDelivery(id, Delivery::Unconfirmed);
    m_endpointById.clear();
    m_keyByEndpoint.clear();
    for (auto &peer : m_peersByKey) peer.online = false;
    setRunningUi(false);
    log(QStringLiteral("[STOP] сокеты закрыты"));
}

QString UdpSyncWindow::endpointKey(const QHostAddress &address, quint16 port)
{
    return address.toString() + QLatin1Char(':') + QString::number(port);
}

QString UdpSyncWindow::ensurePeer(const QString &name, const QHostAddress &address, quint16 port)
{
    if (!validRecipient(address) || !port) return {};
    const auto endpoint = endpointKey(address, port);
    const auto key = m_keyByEndpoint.value(endpoint, endpoint);
    const auto safeName = displayText(name, 48).simplified();
    if (auto existing = m_peersByKey.find(key); existing != m_peersByKey.end()) {
        if (!safeName.isEmpty()) existing->name = safeName;
        return key;
    }
    if (m_peersByKey.size() >= maxConversations) return {};
    Peer peer;
    peer.name = safeName.isEmpty() ? tr("Участник") : safeName;
    peer.address = address;
    peer.port = port;
    peer.item = new QListWidgetItem(m_peers);
    peer.item->setData(Qt::UserRole, key);
    m_peersByKey.insert(key, peer);
    return key;
}

void UdpSyncWindow::refreshPeerList()
{
    int online = 0;
    for (auto &peer : m_peersByKey) {
        const auto state = (peer.online || peer.manual) && m_chat->isRunning();
        if (state) ++online;
        peer.item->setText(peer.unread ? tr("%1   ·   %2 новых").arg(peer.name).arg(peer.unread) : peer.name);
        peer.item->setForeground(palette().brush(state ? QPalette::Active : QPalette::Disabled, QPalette::Text));
        peer.item->setToolTip(state ? tr("Можно отправить сообщение") : tr("Участник не в сети"));
    }
    if (m_chat->isRunning())
        m_peerHint->setText(online ? tr("Доступно: %1").arg(online)
                                   : tr("Пока никого нет. Откройте чат на втором устройстве в этой сети."));
    else
        m_peerHint->setText(tr("Подключитесь в настройках, чтобы найти участников."));
}

void UdpSyncWindow::refreshComposer()
{
    const auto it = m_peersByKey.constFind(m_selectedKey);
    const bool ready = m_chat->isRunning() && it != m_peersByKey.cend() && (it->online || it->manual);
    m_messageEdit->setEnabled(ready);
    m_sendBtn->setEnabled(ready && InputValidation::required(m_messageEdit));
}

void UdpSyncWindow::openManualPeer()
{
    if (!m_chat->isRunning()) return;
    QHostAddress address;
    if (!m_targetAddress->hasAcceptableInput() || !address.setAddress(m_targetAddress->text().trimmed())
        || !validRecipient(address)) {
        m_status->setText(tr("Укажите корректный IPv4-адрес участника."));
        m_targetAddress->setFocus();
        return;
    }
    const auto port = quint16(m_targetPort->value());
    const auto key = ensurePeer({}, address, port);
    auto it = m_peersByKey.find(key);
    if (it == m_peersByKey.end()) return;
    if (!it->online) {
        it->manual = true;
        it->name = tr("Диалог вручную");
    }
    m_peers->setCurrentItem(it->item);
    refreshPeerList();
    renderConversation(true);
    m_settingsToggle->setChecked(false);
    m_messageEdit->setFocus();
}

void UdpSyncWindow::selectPeer()
{
    const auto items = m_peers->selectedItems();
    m_selectedKey = items.isEmpty() ? QString() : items.first()->data(Qt::UserRole).toString();
    if (auto it = m_peersByKey.find(m_selectedKey); it != m_peersByKey.end()) {
        it->unread = 0;
        m_targetAddress->setText(it->address.toString());
        m_targetPort->setValue(it->port);
    }
    refreshPeerList();
    renderConversation(true);
}

void UdpSyncWindow::sendText()
{
    const auto key = m_selectedKey;
    const auto it = m_peersByKey.constFind(key);
    if (!m_chat->isRunning() || it == m_peersByKey.cend() || !(it->online || it->manual)
        || !InputValidation::required(m_messageEdit)) return;
    const auto text = m_messageEdit->text();
    const auto wantsAck = m_ackCheck->isChecked();
    QString error;
    const auto id = m_chat->sendMessage(it->address, it->port, text, wantsAck, &error);
    if (id.isEmpty()) {
        log(QStringLiteral("[ERROR] %1").arg(error));
        m_status->setText(tr("Не удалось отправить. Для длинного сообщения попробуйте разделить текст на части."));
        return;
    }
    if (wantsAck) m_pendingAcks.insert(id, Pending{key, m_clock.elapsed()});
    appendMessage(key, Message{id, text, QDateTime::currentDateTime(),
                               wantsAck ? Delivery::Waiting : Delivery::NoAck});
    m_messageEdit->clear();
    m_messageEdit->setFocus();
    m_status->setText(tr("Подключено · сообщения в пределах локальной сети"));
}

void UdpSyncWindow::onMessageReceived(const QString &fromName, const QString &text, const QHostAddress &sender,
                                     quint16 senderPort, const QString &messageId)
{
    QString key = ensurePeer(fromName, sender, senderPort);
    if (key.isEmpty()) return;
    auto &peer = m_peersByKey[key];
    peer.online = true;
    const auto safe = displayText(text, 4000);
    if (!safe.trimmed().isEmpty()) appendMessage(key, Message{messageId, safe, QDateTime::currentDateTime(), Delivery::Incoming});
    refreshPeerList();
}

void UdpSyncWindow::onPeerFound(const QString &id, const QString &name, const QHostAddress &address, quint16 port)
{
    if (!validRecipient(address) || !port || id.isEmpty()) return;
    auto key = m_endpointById.value(id);
    // One instance may reply on LAN and loopback; keep one conversation.
    if (key.isEmpty()) key = ensurePeer(name, address, port);
    auto peer = m_peersByKey.find(key);
    if (peer == m_peersByKey.end()) return;
    if (m_endpointById.contains(id) || m_endpointById.size() < maxConversations * 4)
        m_endpointById.insert(id, key);
    const auto endpoint = endpointKey(address, port);
    if (!m_peersByKey.contains(endpoint) && m_keyByEndpoint.size() < maxConversations * 4)
        m_keyByEndpoint.insert(endpoint, key);
    const auto safe = displayText(name, 48).simplified();
    if (!safe.isEmpty()) peer->name = safe;
    if (address.isLoopback()) {
        peer->address = address;
        peer->port = port;
    }
    peer->online = true;
    refreshPeerList();
    if (key == m_selectedKey) renderConversation();
    if (m_chat->isRunning()) m_status->setText(tr("Подключено · сообщения в пределах локальной сети"));
}

void UdpSyncWindow::onPeerLeft(const QString &id, const QString &name)
{
    Q_UNUSED(name)
    const auto key = m_endpointById.take(id);
    auto peer = m_peersByKey.find(key);
    if (peer == m_peersByKey.end()) return;
    peer->online = m_endpointById.values().contains(key);
    refreshPeerList();
    if (key == m_selectedKey) renderConversation();
}

void UdpSyncWindow::appendMessage(const QString &peerKey, Message message)
{
    auto peer = m_peersByKey.find(peerKey);
    if (peer == m_peersByKey.end()) return;
    if (message.delivery == Delivery::Incoming && !message.id.isEmpty()) {
        for (const auto &m : std::as_const(peer->messages))
            if (m.delivery == Delivery::Incoming && m.id == message.id) return;
    }
    const bool arriving = message.delivery == Delivery::Incoming;
    peer->messages.append(std::move(message));
    if (peer->messages.size() > maxMessages) {
        const auto former = peer->messages.takeFirst();
        if (former.delivery == Delivery::Waiting) m_pendingAcks.remove(former.id);
    }
    if (peerKey == m_selectedKey) renderConversation(!arriving);
    else if (arriving) peer->unread = qMin(99, peer->unread + 1);
}

void UdpSyncWindow::onDeliveryConfirmed(const QString &messageId)
{
    updateDelivery(messageId, Delivery::Delivered);
}

void UdpSyncWindow::checkPendingAcks()
{
    const auto now = m_clock.elapsed();
    const auto keys = m_pendingAcks.keys();
    for (const auto &id : keys) {
        if (now - m_pendingAcks.value(id).started <= 3000) continue;
        updateDelivery(id, Delivery::Unconfirmed);
        log(QStringLiteral("[TIMEOUT] нет подтверждения по сообщению %1").arg(id.left(8)));
    }
}

void UdpSyncWindow::updateDelivery(const QString &id, Delivery result)
{
    if (!m_pendingAcks.contains(id)) return;
    const auto pending = m_pendingAcks.take(id);
    auto peer = m_peersByKey.find(pending.peerKey);
    if (peer == m_peersByKey.end()) return;
    for (auto &entry : peer->messages) {
        if (entry.id == id && entry.delivery == Delivery::Waiting) {
            entry.delivery = result;
            if (pending.peerKey == m_selectedKey) renderConversation();
            return;
        }
    }
}

void UdpSyncWindow::renderConversation(bool jumpToEnd)
{
    const auto peer = m_peersByKey.constFind(m_selectedKey);
    const bool chosen = peer != m_peersByKey.cend();
    const bool ready = chosen && m_chat->isRunning() && (peer->online || peer->manual);
    m_conversationTitle->setText(chosen ? peer->name : tr("Переписка"));
    m_conversationDetails->setText(!chosen ? tr("Сообщения хранятся до закрытия TaskTracker.")
        : !ready ? tr("Участник сейчас недоступен. История открыта для просмотра.")
        : peer->online ? tr("Локальный диалог") : tr("Участник добавлен вручную"));
    refreshComposer();
    if (!chosen || peer->messages.isEmpty()) {
        m_conversation->hide();
        m_emptyConversation->setText(!chosen
            ? tr("Выберите участника слева.\n\nЕсли список пуст, откройте чат в другом TaskTracker в той же сети.")
            : ready ? tr("Здесь пока нет сообщений.\nНапишите первое сообщение внизу.")
                    : tr("Здесь пока нет сообщений.\nДождитесь подключения участника."));
        m_emptyConversation->show();
        return;
    }
    auto *scroll = m_conversation->verticalScrollBar();
    const auto oldScroll = scroll->value();
    const bool stickBottom = jumpToEnd || oldScroll >= scroll->maximum() - 15;
    m_emptyConversation->hide();
    m_conversation->show();

    // HTML is only owned formatting; every user-controlled name and message is escaped.
    const auto paper = m_conversation->palette().color(QPalette::Base);
    const auto ink = m_conversation->palette().color(QPalette::Text);
    const auto primary = m_conversation->palette().color(QPalette::Highlight);
    const auto muted = mix(ink, paper, 36).name();
    const auto accent = mix(ink, primary, 67).name();
    const auto body = ink.name();
    const auto incomingFill = mix(paper, ink, 5).name();
    const auto outgoingFill = mix(paper, primary, 13).name();
    QString html = QStringLiteral("<html><body style='color:%1'>").arg(body);
    QDate date;
    QDateTime prevTime;
    bool previousOutgoing = false;
    for (const auto &m : peer->messages) {
        if (date != m.at.date()) {
            date = m.at.date();
            html += QStringLiteral("<p align='center' style='color:%1;font-size:small'>%2</p>")
                        .arg(muted, date == QDate::currentDate() ? tr("Сегодня")
                                                               : date.toString(QStringLiteral("dd.MM.yyyy")));
            prevTime = {};
        }
        const bool outgoing = m.delivery != Delivery::Incoming;
        const auto alignment = outgoing ? QStringLiteral("right") : QStringLiteral("left");
        const bool newGroup = !prevTime.isValid() || previousOutgoing != outgoing
                              || prevTime.secsTo(m.at) > 180;
        if (newGroup) {
            html += QStringLiteral("<p align='%1' style='margin-top:12px;margin-bottom:1px;color:%2'><b>%3</b></p>")
                        .arg(alignment, outgoing ? accent : body,
                             outgoing ? tr("Вы") : peer->name.toHtmlEscaped());
        }
        auto text = m.text.toHtmlEscaped();
        text.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
        QString result;
        switch (m.delivery) {
        case Delivery::Incoming: break;
        case Delivery::Waiting: result = tr("Ожидает подтверждения"); break;
        case Delivery::Delivered: result = tr("Доставлено"); break;
        case Delivery::Unconfirmed: result = tr("Нет подтверждения"); break;
        case Delivery::NoAck: result = tr("Отправлено без подтверждения"); break;
        }
        const auto timestamp = m.at.time().toString(QStringLiteral("HH:mm"));
        html += QStringLiteral("<table width='100%' cellpadding='4' cellspacing='0'><tr>"
                               "%1<td width='68%' bgcolor='%2'><p align='%3' style='margin:0'>%4</p>"
                               "<p align='%3' style='margin:0;color:%5;font-size:small'>%6</p></td>"
                               "%7</tr></table><p style='margin:0;font-size:3px'>&nbsp;</p>")
                    .arg(outgoing ? QStringLiteral("<td width='32%'>&nbsp;</td>") : QString(),
                         outgoing ? outgoingFill : incomingFill, alignment, text, muted,
                         result.isEmpty() ? timestamp : timestamp + QStringLiteral(" · ") + result,
                         outgoing ? QString() : QStringLiteral("<td width='32%'>&nbsp;</td>"));
        previousOutgoing = outgoing;
        prevTime = m.at;
    }
    html += QStringLiteral("</body></html>");
    m_conversation->setHtml(html);
    scroll->setValue(stickBottom ? scroll->maximum() : oldScroll);
}

void UdpSyncWindow::closeEvent(QCloseEvent *event)
{
    hide();
    event->accept();
}
