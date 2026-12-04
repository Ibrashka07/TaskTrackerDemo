#ifndef ABOUTDIALOG_H
#define ABOUTDIALOG_H

#include <QDialog>

// НОВОЕ (ЛР8): Диалог «О программе» с плавным появлением/исчезновением
// через windowOpacity. windowOpacity — стандартное свойство QWidget,
// работает ТОЛЬКО у окон верхнего уровня (QDialog — как раз такое).
//
// ЗАЩИТА: Q_OBJECT НЕ нужен — собственных сигналов/свойств нет.
class AboutDialog : public QDialog
{
public:
    explicit AboutDialog(QWidget *parent = nullptr);

    void showAnimated();        // windowOpacity 0 -> 1
    void fadeOutAndClose();     // windowOpacity 1 -> 0, затем hide()
};

#endif // ABOUTDIALOG_H