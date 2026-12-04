#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include <QPointer>
#include <QVBoxLayout>
#include <QTimer>          // НОВОЕ (ЛР3): таймер автосохранения
#include <QFormLayout>     // НОВОЕ (ЛР4): адаптивная форма
#include <QListView>       // НОВОЕ (ЛР5): View для списка
#include <QStringListModel>// НОВОЕ (ЛР5): Модель данных
#include <QEasingCurve>    // НОВОЕ (ЛР8): кривые анимации
#include "widgets.h"
#include "numericfilter.h" // НОВОЕ (ЛР7): фильтр для цифр

// НОВОЕ (ЛР8): forward declaration классов анимаций
class LoadingSpinner;
class NotificationWidget;
class EditTaskDialog;

class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent *event) override;   // (ЛР4)

private slots:
    void moveMovableWidget(); // (ЛР2)
    void deletePanel();       // (ЛР2)
    void demoDetaching();     // (ЛР2)

    void onAddTask();         // (ЛР4)
    void onDeleteTask();
    void onSave();            // (ЛР3+ЛР8: запускает «сохранение» со спиннером)
    void onSettings();
    void setCompactMode();
    void setComfortableMode();
    void dumpSizePolicies();

    void addItem();           // (ЛР5) + ЛР8: уведомление + группа анимаций
    void removeSelected();    // (ЛР5) + ЛР8: уведомление + пульс
    void clearAll();          // (ЛР5) + ЛР8: уведомление + пульс

    void onNew();             // (ЛР7)
    void onFind();            // (ЛР7)
    void onClearAllShortcut();// (ЛР7)

    // НОВОЕ (ЛР8): слоты, привязанные к реальным действиям трекера
    void editSelectedTask();   // двойной клик по задаче -> EditTaskDialog (fade)
    void finishSaveAnimation();// завершение эмуляции сохранения -> уведомление

private:
    void setupUi();
    void setStatus(const QString &text);
    void setupAutoSave();      // (ЛР3)
    void logUserAction(const QString &action); // (ЛР3)
    void updateProgress();     // (ЛР6+ЛР8: пульс)
    QEasingCurve selectedEasing() const;       // (ЛР8)

    QPointer<QVBoxLayout> m_rootLayout;
    QPointer<QFormLayout> m_addTaskForm;
    QPointer<LogLineEdit> m_taskNameInput;
    QPointer<LogLineEdit> m_taskPriorityInput;

    QPointer<LogLabel> m_title;
    QPointer<LogLabel> m_status;

    QStringListModel *m_model;
    QListView        *m_view;

    class ProgressWidget *m_progressWidget;

    QPointer<LogButton> m_addBtn;
    QPointer<LogButton> m_deleteBtn;
    QPointer<LogButton> m_saveBtn;
    QPointer<LogButton> m_settingsBtn;

    QPointer<LogButton> m_compactBtn;
    QPointer<LogButton> m_comfortBtn;
    QPointer<LogButton> m_dumpBtn;

    NumericFilter *m_numericFilter;

    QTimer m_autoSaveTimer; // (ЛР3)
    QList<QWidget*> m_trackedFields; // (ЛР4)

    // ============================================================
    // НОВОЕ (ЛР8): элементы анимаций, привязанные к реальным фичам
    // ============================================================
    LoadingSpinner     *m_spinner = nullptr;        // индикатор «сохранения»
    NotificationWidget *m_notification = nullptr;   // «Задача добавлена» и т.п.
    EditTaskDialog     *m_editDialog = nullptr;     // правка задачи с fade

    QPointer<LogLabel> m_easingLabel;               // подпись комбобокса
    // Комбобокс оставляем: кривую выбирает пользователь — это реальная настройка
    class QComboBox *m_easingCombo = nullptr;
};

#endif // MAINWINDOW_H