#include "notificationwidget.h"

#include <QDebug>
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QLabel>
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

    qDebug() << "[CREATE] NotificationWidget";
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