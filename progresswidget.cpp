#include "progresswidget.h"
#include <QPainter>
#include <QMouseEvent>
#include <QDebug>
// НОВОЕ (ЛР8): для анимации пульсации
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>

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

// НОВОЕ (ЛР8): сеттер анимируемого свойства "pulse".
// ЗАЩИТА: вызывает update() (иначе значение меняется, а картинка — нет)
// и эмитит NOTIFY-сигнал.
void ProgressWidget::setPulse(qreal p)
{
    if (qFuzzyCompare(m_pulse, p)) return;
    m_pulse = p;
    update();
    emit pulseChanged(m_pulse);
}

// НОВОЕ (ЛР8): короткая пульсация 1.0 -> 1.25 -> 1.0.
// Внутри — QSequentialAnimationGroup из двух QPropertyAnimation на "pulse".
// Радиус отрисовки умножается на m_pulse в paintEvent().
void ProgressWidget::playPulse()
{
    auto *seq = new QSequentialAnimationGroup(this);

    auto *up = new QPropertyAnimation(this, "pulse", seq);
    up->setDuration(180);
    up->setStartValue(1.0);
    up->setEndValue(1.25);
    up->setEasingCurve(QEasingCurve::OutQuad);

    auto *down = new QPropertyAnimation(this, "pulse", seq);
    down->setDuration(220);
    down->setStartValue(1.25);
    down->setEndValue(1.0);
    down->setEasingCurve(QEasingCurve::InOutQuad);

    seq->addAnimation(up);
    seq->addAnimation(down);
    seq->start(QAbstractAnimation::DeleteWhenStopped);
    qDebug() << "[PULSE] прогресс-виджет пульсирует";
}

void ProgressWidget::paintEvent(QPaintEvent * /*event*/)
{
    // ЗАЩИТА (ЛР6): QPainter создается ТОЛЬКО здесь.
    QPainter p(this);

    // ЗАЩИТА: Включаем сглаживание, чтобы круги были ровными.
    p.setRenderHint(QPainter::Antialiasing, true);

    // НОВОЕ (ЛР8): учитываем коэффициент пульсации m_pulse (анимируется).
    // Чем больше m_pulse, тем меньше отступ — кольцо «раздувается».
    const int margin = 10 - static_cast<int>((m_pulse - 1.0) * 10);

    // 1. Рисуем фоновый серый круг
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e0e0e0"));
    p.drawEllipse(rect().adjusted(margin, margin, -margin, -margin));

    // 2. Рисуем цветной прогресс (дугу)
    double ratio = static_cast<double>(m_completed) / m_total;
    int spanAngle = static_cast<int>(ratio * 360 * 16); // Угол в 1/16 долях градуса

    p.setBrush(QColor("#2ecc71")); // Зеленый цвет
    // drawPie рисует сектор. Начинаем с 12 часов (90 * 16), идем по часовой.
    p.drawPie(rect().adjusted(margin, margin, -margin, -margin), 90 * 16, -spanAngle);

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
        // НОВОЕ (ЛР8): по клику запускаем пульсацию — наглядная демонстрация
        // анимации кастомного свойства прямо в «Трекере задач».
        playPulse();
    }
}