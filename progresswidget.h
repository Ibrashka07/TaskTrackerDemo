#ifndef PROGRESSWIDGET_H
#define PROGRESSWIDGET_H

#include <QWidget>

// НОВОЕ (ЛР6): Кастомный виджет для визуализации прогресса задач.
// НОВОЕ (ЛР8): Добавлено анимируемое свойство "pulse" (Q_PROPERTY
// с READ/WRITE/NOTIFY) — короткая пульсация кольца при изменении прогресса.
// Это второй пример Q_PROPERTY в проекте (первый — LoadingSpinner::angle).
class ProgressWidget : public QWidget
{
    Q_OBJECT // ЗАЩИТА (ЛР6): нужен для MOC (Q_PROPERTY и NOTIFY-сигналы)
    // НОВОЕ (ЛР8): анимируемое свойство пульсации.
    // READ/WRITE/NOTIFY — по требованию артефакта КТ-3.2.
    Q_PROPERTY(qreal pulse READ pulse WRITE setPulse NOTIFY pulseChanged)

public:
    explicit ProgressWidget(QWidget *parent = nullptr);

    void setProgress(int completed, int total);

    // НОВОЕ (ЛР8): доступ к анимируемому свойству "pulse".
    qreal pulse() const { return m_pulse; }
    void setPulse(qreal p);   // сеттер зовёт update() и эмитит NOTIFY
    void playPulse();         // короткая анимация пульсации 1.0 -> 1.25 -> 1.0

signals:
    // НОВОЕ (ЛР8): NOTIFY-сигнал свойства "pulse".
    void pulseChanged(qreal pulse);

protected:
    // ЗАЩИТА: Переопределяем paintEvent для кастомной отрисовки.
    void paintEvent(QPaintEvent *event) override;

    // ЗАЩИТА (ЛР6): Обработка мыши (клик по виджету).
    void mousePressEvent(QMouseEvent *event) override;

private:
    int m_completed;
    int m_total;
    qreal m_pulse = 1.0;   // НОВОЕ (ЛР8): коэффициент пульсации
};

#endif // PROGRESSWIDGET_H