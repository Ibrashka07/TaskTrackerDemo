#include "progresswidget.h"
#include <QPainter>
#include <QPropertyAnimation>

ProgressWidget::ProgressWidget(QWidget *parent)
    : QWidget(parent), m_animation(new QPropertyAnimation(this, "displayRatio", this))
{
    setFixedSize(114, 114);
    m_animation->setDuration(220);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
}

void ProgressWidget::setProgress(int completed, int total)
{
    total = qMax(0, total);
    completed = qBound(0, completed, total);
    setAccessibleName(tr("Выполнено %1 из %2 задач").arg(completed).arg(total));
    setToolTip(accessibleName());
    if (m_completed == completed && m_total == total) return;
    m_completed = completed;
    m_total = total;
    const qreal target = total == 0 ? 0.0 : qreal(completed) / total;
    m_animation->stop();
    m_animation->setStartValue(m_ratio);
    m_animation->setEndValue(target);
    m_animation->start();
    update();
}

void ProgressWidget::setDisplayRatio(qreal ratio)
{
    m_ratio = ratio;
    update();
}

void ProgressWidget::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto ring = rect().adjusted(13, 13, -13, -13);
    painter.setPen(QPen(palette().color(QPalette::Mid), 8, Qt::SolidLine, Qt::RoundCap));
    painter.drawArc(ring, 0, 360 * 16);
    if (m_ratio > 0) {
        painter.setPen(QPen(QColor("#198754"), 8, Qt::SolidLine, Qt::RoundCap));
        painter.drawArc(ring, 90 * 16, -qRound(m_ratio * 360 * 16));
    }
    painter.setPen(palette().color(QPalette::WindowText));
    auto font = painter.font();
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("%1 / %2").arg(m_completed).arg(m_total));
}
