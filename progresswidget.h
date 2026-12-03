#ifndef PROGRESSWIDGET_H
#define PROGRESSWIDGET_H

#include <QWidget>

// НОВОЕ (ЛР6): Кастомный виджет для визуализации прогресса задач.
// Q_OBJECT нужен, если мы захотим добавить сигналы, но пока мы просто
// перерисовываем данные, поэтому можно и без него.
// Но для чистоты и будущего развития (например, сигнал clicked) добавим.
class ProgressWidget : public QWidget
{
    Q_OBJECT // ЗАЩИТА (ЛР6): нужен, если будем делать сигналы (пока не будем, но пусть будет)

public:
    explicit ProgressWidget(QWidget *parent = nullptr);

    void setProgress(int completed, int total);

protected:
    // ЗАЩИТА: Переопределяем paintEvent для кастомной отрисовки.
    void paintEvent(QPaintEvent *event) override;

    // ЗАЩИТА (ЛР6): Обработка мыши (клик по виджету).
    void mousePressEvent(QMouseEvent *event) override;

private:
    int m_completed;
    int m_total;
};

#endif // PROGRESSWIDGET_H