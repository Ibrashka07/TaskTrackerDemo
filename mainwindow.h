#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include <QPointer>
#include <QVBoxLayout>
#include <QTimer>          // НОВОЕ (ЛР3): таймер автосохранения
#include <QFormLayout>     // НОВОЕ (ЛР4): адаптивная форма
#include <QListView>       // НОВОЕ (ЛР5): View для списка
#include <QStringListModel>// НОВОЕ (ЛР5): Модель данных
#include "widgets.h"
#include "numericfilter.h" // НОВОЕ (ЛР7): фильтр для цифр

class MainWindow : public QWidget
{
    Q_OBJECT
    // Q_OBJECT обязателен: есть слоты кнопок и вызовы connect()

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    // НОВОЕ (ЛР4): логирование изменения размера окна
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void moveMovableWidget(); // (ЛР2)
    void deletePanel();       // (ЛР2)
    void demoDetaching();     // (ЛР2)

    void onAddTask();         // (ЛР4)
    void onDeleteTask();
    void onSave();
    void onSettings();
    void setCompactMode();
    void setComfortableMode();
    void dumpSizePolicies();

    // НОВОЕ (ЛР5): CRUD через модель
    void addItem();
    void removeSelected();
    void clearAll();

    // НОВОЕ (ЛР7): слоты для горячих клавиш
    void onNew();
    void onFind();
    void onClearAllShortcut();

private:
    void setupUi();
    void setStatus(const QString &text);
    void setupAutoSave();      // (ЛР3)
    void logUserAction(const QString &action); // (ЛР3)
    void updateProgress();     // (ЛР6)

    QPointer<QVBoxLayout> m_rootLayout;
    QPointer<QFormLayout> m_addTaskForm;
    QPointer<LogLineEdit> m_taskNameInput;
    QPointer<LogLineEdit> m_taskPriorityInput;

    QPointer<LogLabel> m_title;
    QPointer<LogLabel> m_status;

    // НОВОЕ (ЛР5): Заменяем старую панель на Модель и View
    QStringListModel *m_model;
    QListView        *m_view;

    // НОВОЕ (ЛР6): Кастомный виджет для визуализации прогресса
    class ProgressWidget *m_progressWidget;

    QPointer<LogButton> m_addBtn;
    QPointer<LogButton> m_deleteBtn;
    QPointer<LogButton> m_saveBtn;
    QPointer<LogButton> m_settingsBtn;

    QPointer<LogButton> m_compactBtn;
    QPointer<LogButton> m_comfortBtn;
    QPointer<LogButton> m_dumpBtn;

    // НОВОЕ (ЛР7): Фильтр для поля "Приоритет"
    NumericFilter *m_numericFilter;

    QTimer m_autoSaveTimer; // (ЛР3)
    QList<QWidget*> m_trackedFields; // (ЛР4)
};

#endif // MAINWINDOW_H