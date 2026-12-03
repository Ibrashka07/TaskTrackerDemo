#include "progresswidget.h"
#include <QPainter>
#include <QMouseEvent>
#include <QDebug>

ProgressWidget::ProgressWidget(QWidget *parent)
    : QWidget(parent), m_completed(0), m_total(1)
{
    setMinimumSize(150, 150);
}

void ProgressWidget::setProgress(int completed, int total)
{
    m_completed = completed;
    m_total = (total > 0) ? total : 1; // Защита от деления на ноль

    // ЗАЩИТА (ЛР6): Просим перерисовать виджет после изменения данных.
    update();
}

void ProgressWidget::paintEvent(QPaintEvent * /*event*/)
{
    // ЗАЩИТА (ЛР6): QPainter создается ТОЛЬКО здесь.
    QPainter p(this);

    // ЗАЩИТА: Включаем сглаживание, чтобы круги были ровными.
    p.setRenderHint(QPainter::Antialiasing, true);

    // 1. Рисуем фоновый серый круг
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e0e0e0"));
    p.drawEllipse(rect().adjusted(10, 10, -10, -10));

    // 2. Рисуем цветной прогресс (дугу)
    double ratio = static_cast<double>(m_completed) / m_total;
    int spanAngle = static_cast<int>(ratio * 360 * 16); // Угол в 1/16 долях градуса

    p.setBrush(QColor("#2ecc71")); // Зеленый цвет
    // drawPie рисует сектор. Начинаем с 12 часов (90 * 16), идем по часовой.
    p.drawPie(rect().adjusted(10, 10, -10, -10), 90 * 16, -spanAngle);

    // 3. Рисуем текст поверх
    p.setPen(Qt::black);
    QFont font = p.font();
    font.setPointSize(16);
    font.setBold(true);
    p.setFont(font);

    QString text = QString("%1 / %2").arg(m_completed).arg(m_total);
    p.drawText(rect(), Qt::AlignCenter, text);
}

void ProgressWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        qDebug() << "[MOUSE] Клик по прогресс-бару! Прогресс:"
                 << m_completed << "/" << m_total;
        // ЗАЩИТА (ЛР6): Здесь можно было бы обновить данные и вызвать update(),
        // но в нашем проекте прогресс зависит от списка задач.
    }
}