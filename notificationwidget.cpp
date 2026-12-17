#include "notificationwidget.h"

#include <QDebug>
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QLabel>
#include <QMenu>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTextStream>
#include <QtSystemDetection>

#include <cstdio>
#include <QPaintEvent>
#include <QPainter>
#include <QPauseAnimation>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QVBoxLayout>

NotificationWidget::NotificationWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 10, 12, 10);

    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setFixedWidth(236);
    m_label->setStyleSheet(QStringLiteral("color: white;"));
    lay->addWidget(m_label);

    // Прозрачность дочернего виджета — через QGraphicsOpacityEffect.
    m_opacity = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(m_opacity);
    m_opacity->setOpacity(0.0);

    // НОВОЕ (ЛР8): sequential-группа; по finished — скрываем уведомление.
    m_group = new QSequentialAnimationGroup(this);
    connect(m_group, &QSequentialAnimationGroup::finished, this, [this] {
        hide();
        qDebug() << "[NOTIFY] группа завершена, уведомление скрыто";
    });

    createTrayIfAvailable();
    qDebug() << "[CREATE] NotificationWidget";
}

void NotificationWidget::createTrayIfAvailable()
{
#if defined(Q_OS_WIN)
    if (m_tray || !QSystemTrayIcon::isSystemTrayAvailable())
        return;

    const auto icon = style()->standardIcon(QStyle::SP_ComputerIcon);
    if (icon.isNull())
        return;

    m_tray = new QSystemTrayIcon(icon, this);
    m_tray->setToolTip(tr("Трекер задач"));
    auto *menu = new QMenu(this);
    auto *showWindow = menu->addAction(tr("Показать трекер"));
    auto *closeWindow = menu->addAction(tr("Закрыть трекер"));
    auto *topLevel = window();
    const auto reveal = [topLevel] {
        if (topLevel->isMinimized())
            topLevel->showNormal();
        else
            topLevel->show();
        topLevel->raise();
        topLevel->activateWindow();
    };
    connect(showWindow, &QAction::triggered, this, reveal);
    // close() запускает обычную проверку несохранённых изменений MainWindow.
    connect(closeWindow, &QAction::triggered, this, [topLevel] { topLevel->close(); });
    connect(m_tray, &QSystemTrayIcon::activated, this, [reveal](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::DoubleClick)
            reveal();
    });
    m_tray->setContextMenu(menu);
    m_tray->show();
#endif
}

void NotificationWidget::showPlatformNotification(const QString &text)
{
    // Окно показывает сообщение всегда: ОС или её настройки могут скрыть баннер.
    showAnimated(text);
#if defined(Q_OS_WIN)
    createTrayIfAvailable();
    if (m_tray && QSystemTrayIcon::isSystemTrayAvailable() && QSystemTrayIcon::supportsMessages()) {
        m_tray->showMessage(tr("Трекер задач"), text, QSystemTrayIcon::Information);
        return;
    }
    qInfo() << "[PLATFORM] Уведомление доступно только в окне приложения";
#elif defined(Q_OS_LINUX)
    // Прямой вывод нужен для демонстрации даже с файловым обработчиком сообщений Qt.
    QTextStream errorStream(stderr);
    errorStream << "[TaskTracker/Linux] " << text << Qt::endl;
#endif
}

void NotificationWidget::showAnimated(const QString &text,
                                      int slideMs, int holdMs, int fadeMs)
{
    if (!parentWidget())
        return;

    m_label->setText(text);

    // Размер под текст и позиция: старт ЗА правой границей родителя.
    const int h = m_label->sizeHint().height() + 20;
    setFixedSize(260, h);

    const QRect target(parentWidget()->width() - width() - 12, 12, width(), h);
    const QRect offscreen(parentWidget()->width(), 12, width(), h);

    setGeometry(offscreen);
    m_opacity->setOpacity(1.0);
    raise();
    show();

    // ЗАЩИТА (ЛР8): clear() перед пересборкой обязателен — группа владеет
    // дочерними анимациями и удаляет их; иначе они накапливались бы.
    m_group->clear();

    auto *slide = new QPropertyAnimation(this, "geometry");
    slide->setDuration(slideMs);
    slide->setStartValue(offscreen);
    slide->setEndValue(target);
    slide->setEasingCurve(QEasingCurve::OutCubic);   // быстрый выезд с доводкой

    auto *pause = new QPauseAnimation(holdMs);       // «пустая» анимация-пауза

    auto *fade = new QPropertyAnimation(m_opacity, "opacity");
    fade->setDuration(fadeMs);
    fade->setStartValue(1.0);
    fade->setEndValue(0.0);
    fade->setEasingCurve(QEasingCurve::InQuad);

    m_group->addAnimation(slide);
    m_group->addAnimation(pause);
    m_group->addAnimation(fade);
    m_group->start();

    qDebug() << "[NOTIFY] показ: slide" << slideMs << "mc, hold" << holdMs
             << "mc, fade" << fadeMs << "mc";
}

void NotificationWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(44, 62, 80, 235));
    p.drawRoundedRect(rect(), 10, 10);
}