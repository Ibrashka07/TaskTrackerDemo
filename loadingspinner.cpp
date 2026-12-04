#include "loadingspinner.h"

#include <QDebug>
#include <QEasingCurve>
#include <QGraphicsOpacityEffect>
#include <QPaintEvent>
#include <QPainter>
#include <QPropertyAnimation>

LoadingSpinner::LoadingSpinner(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(96, 96);

    // ЗАЩИТА (ЛР8): Для дочернего виджета windowOpacity не работает —
    // только QGraphicsOpacityEffect. Эффект — QObject со свойством "opacity".
    m_opacity = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(m_opacity);
    m_opacity->setOpacity(0.0);   // старт невидимым

    // НОВОЕ (ЛР8): Бесконечное равномерное вращение.
    // Анимируем СОБСТВЕННОЕ свойство "angle" (см. Q_PROPERTY выше).
    m_spinAnim = new QPropertyAnimation(this, "angle", this);
    m_spinAnim->setStartValue(0);
    m_spinAnim->setEndValue(360);
    m_spinAnim->setDuration(1200);
    m_spinAnim->setLoopCount(-1);                      // -1 = бесконечно
    m_spinAnim->setEasingCurve(QEasingCurve::Linear);  // равномерно

    qDebug() << "[CREATE] LoadingSpinner (angle/spinColor зарегистрированы MOC)";
}

void LoadingSpinner::setAngle(int a)
{
    if (m_angle == a) return;   // не дёргаем NOTIFY зря
    m_angle = a;
    update();                   // БЕЗ этой строки свойство меняется, а картинка — нет
    emit angleChanged(m_angle); // NOTIFY
}

void LoadingSpinner::setSpinColor(const QColor &c)
{
    if (m_spinColor == c) return;
    m_spinColor = c;
    update();
    emit spinColorChanged(m_spinColor); // NOTIFY
}

void LoadingSpinner::startSpin()
{
    m_spinAnim->start();
    qDebug() << "[SPIN] start (angle 0->360, Linear, loop=-1)";
}

void LoadingSpinner::stopSpin()
{
    m_spinAnim->stop();
    qDebug() << "[SPIN] stop";
}

bool LoadingSpinner::spinning() const
{
    return m_spinAnim->state() == QAbstractAnimation::Running;
}

void LoadingSpinner::fadeIn(int ms)
{
    // ЗАЩИТА (ЛР8): DeleteWhenStopped — одноразовая анимация удаляет себя сама.
    auto *a = new QPropertyAnimation(m_opacity, "opacity", this);
    a->setDuration(ms);
    a->setStartValue(m_opacity->opacity());
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::OutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void LoadingSpinner::fadeOut(int ms)
{
    auto *a = new QPropertyAnimation(m_opacity, "opacity", this);
    a->setDuration(ms);
    a->setStartValue(m_opacity->opacity());
    a->setEndValue(0.0);
    a->setEasingCurve(QEasingCurve::OutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void LoadingSpinner::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // Поворот системы координат вокруг центра (приём ЛР6).
    p.save();
    p.translate(rect().center());
    p.rotate(m_angle);

    // 12 точек с градиентом прозрачности — классический вид спиннера.
    const int radius = 34;
    const int dot = 8;
    for (int i = 0; i < 12; ++i) {
        p.save();
        p.rotate(i * 30);
        QColor c = m_spinColor;
        c.setAlpha(40 + (215 * i) / 11);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawEllipse(QRect(-dot / 2, -radius - dot / 2, dot, dot));
        p.restore();
    }
    p.restore();

    // ЗАЩИТА: qDebug здесь НЕТ намеренно — paintEvent вызывается каждый кадр,
    // лог затопил бы консоль и тормозил UI.
}