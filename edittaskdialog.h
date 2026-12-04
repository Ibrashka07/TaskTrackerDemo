#ifndef EDITTASKDIALOG_H
#define EDITTASKDIALOG_H

#include <QDialog>
#include <QString>

class QLineEdit;
class QPushButton;

// НОВОЕ (ЛР8): Диалог редактирования задачи с плавным появлением/исчезновением
// через windowOpacity. Это РЕАЛЬНАЯ функция трекера (правка названия задачи),
// а не демонстрационный «About».
//
// windowOpacity — стандартное свойство QWidget, работает ТОЛЬКО у окон
// верхнего уровня (QDialog — как раз такое). Для дочерних виджетов —
// QGraphicsOpacityEffect (см. LoadingSpinner/NotificationWidget).
//
// ЗАЩИТА: Q_OBJECT НЕ нужен — собственных сигналов/свойств нет,
// только методы и лямбды-приёмники.
class EditTaskDialog : public QDialog
{
public:
    explicit EditTaskDialog(QWidget *parent = nullptr);

    // Открыть диалог для редактирования текста задачи.
    // Возвращает отредактированный текст через outText (если пользователь нажал «Сохранить»).
    // Возвращает true, если пользователь подтвердил изменения.
    bool editTask(const QString &currentText, QString &outText);

    void showAnimated();        // windowOpacity 0 -> 1
    void fadeOutAndClose();     // windowOpacity 1 -> 0, затем accept/hide

private:
    QLineEdit   *m_edit = nullptr;
    QPushButton *m_okBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};

#endif // EDITTASKDIALOG_H