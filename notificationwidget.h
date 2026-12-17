#ifndef NOTIFICATIONWIDGET_H
#define NOTIFICATIONWIDGET_H

#include <QWidget>

class QLabel;
class QGraphicsOpacityEffect;
class QSequentialAnimationGroup;
class QSystemTrayIcon;

// НОВОЕ (ЛР8): Всплывающее уведомление в стиле «Трекера задач»
// (например, «Данные сохранены»). Выезжает сбоку (geometry) -> пауза ->
// fade (opacity эффекта) -> hide.
//
// ЗАЩИТА: Q_OBJECT НЕ нужен — собственных сигналов/свойств нет,
// только методы и лямбды-приёмники (граница макроса из ЛР4/ЛР5).
class NotificationWidget : public QWidget
{
public:
    explicit NotificationWidget(QWidget *parent = nullptr);

    void showAnimated(const QString &text,
                      int slideMs = 400, int holdMs = 1500, int fadeMs = 350);

    // Только для общих сообщений без названий задач и других данных пользователя.
    void showPlatformNotification(const QString &text);

protected:
    void paintEvent(QPaintEvent *event) override;   // скруглённая плашка

private:
    void createTrayIfAvailable();
    QSystemTrayIcon *m_tray = nullptr;
    QLabel *m_label = nullptr;
    QGraphicsOpacityEffect *m_opacity = nullptr;
    // НОВОЕ (ЛР8): QSequentialAnimationGroup — slide -> pause -> fade.
    // Группа владеет дочерними анимациями и удаляет их вместе с собой.
    QSequentialAnimationGroup *m_group = nullptr;
};

#endif // NOTIFICATIONWIDGET_H