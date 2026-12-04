#ifndef LOADINGSPINNER_H
#define LOADINGSPINNER_H

#include <QColor>
#include <QWidget>

// forward declaration: заголовок остаётся лёгким
class QPropertyAnimation;
class QGraphicsOpacityEffect;

// НОВОЕ (ЛР8): Кастомный виджет-спиннер (вращающийся индикатор загрузки).
// Наследует QWidget, переопределяет paintEvent(), рисует через QPainter.
// Угол поворота анимируется через QPropertyAnimation и свойство "angle",
// объявленное через Q_PROPERTY с READ/WRITE/NOTIFY — как требует артефакт КТ-3.2.
//
// ЗАЩИТА: Q_OBJECT обязателен. Без него MOC не зарегистрирует Q_PROPERTY,
// и QPropertyAnimation молча не найдёт "angle" (рантайм-предупреждение
// "non-existing property", а не ошибка сборки).
class LoadingSpinner : public QWidget
{
    Q_OBJECT
    // ЗАЩИТА (ЛР8): READ/WRITE обязательны для анимации (анимация пишет
    // значение через сеттер на каждом тике). NOTIFY нужен для привязок
    // (сигнал испускается при изменении свойства) — по требованию артефакта.
    Q_PROPERTY(int angle READ angle WRITE setAngle NOTIFY angleChanged)
    Q_PROPERTY(QColor spinColor READ spinColor WRITE setSpinColor NOTIFY spinColorChanged)

public:
    explicit LoadingSpinner(QWidget *parent = nullptr);

    int angle() const { return m_angle; }
    void setAngle(int a);                 // сеттер ОБЯЗАН звать update()

    QColor spinColor() const { return m_spinColor; }
    void setSpinColor(const QColor &c);

    void startSpin();
    void stopSpin();
    bool spinning() const;

    // Прозрачность дочернего виджета: windowOpacity тут НЕ работает,
    // поэтому используем QGraphicsOpacityEffect и анимируем его "opacity".
    void fadeIn(int ms = 300);
    void fadeOut(int ms = 300);

signals:
    // НОВОЕ (ЛР8): NOTIFY-сигналы свойств (требование артефакта READ/WRITE/NOTIFY).
    // Позволяют подписаться на изменение угла/цвета без опроса.
    void angleChanged(int angle);
    void spinColorChanged(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;   // рисование по данным m_angle

private:
    int m_angle = 0;
    QColor m_spinColor = QColor("#3498db");

    QPropertyAnimation *m_spinAnim = nullptr;       // angle 0..360, бесконечно
    QGraphicsOpacityEffect *m_opacity = nullptr;    // fade in/out
};

#endif // LOADINGSPINNER_H