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
#include "progresswidget.h" // НОВОЕ (ЛР6)

class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void moveMovableWidget();
    void deletePanel();
    void demoDetaching();

    void onAddTask();
    void onDeleteTask();
    void onSave();
    void onSettings();
    void setCompactMode();
    void setComfortableMode();
    void dumpSizePolicies();

    // НОВОЕ (ЛР5): CRUD через модель
    void addItem();           // Добавить из поля
    void removeSelected();    // Удалить выбранное (с QMessageBox)
    void clearAll();          // Очистить всё (с QMessageBox)

private:
    void setupUi();
    void setStatus(const QString &text);
    void setupAutoSave();
    void logUserAction(const QString &action);

    QPointer<QVBoxLayout> m_rootLayout;
    QPointer<QFormLayout> m_addTaskForm;
    QPointer<LogLineEdit> m_taskNameInput;
    QPointer<LogLineEdit> m_taskPriorityInput;

    QPointer<LogLabel> m_title;
    QPointer<LogLabel> m_status;

    // НОВОЕ (ЛР5): Заменяем старую панель на Модель и View
    QStringListModel *m_model;
    QListView        *m_view;

    QPointer<LogButton>  m_movableBtn; // Оставляем для ЛР2
    QPointer<LogButton>  m_moveButton;
    QPointer<LogButton>  m_deleteButton;

    QPointer<LogButton>  m_addBtn;
    QPointer<LogButton>  m_deleteBtn;
    QPointer<LogButton>  m_saveBtn;
    QPointer<LogButton>  m_settingsBtn;

    QPointer<LogButton>  m_compactBtn;
    QPointer<LogButton>  m_comfortBtn;
    QPointer<LogButton>  m_dumpBtn;

    QTimer m_autoSaveTimer;
    QList<QWidget*> m_trackedFields;
    ProgressWidget *m_progressWidget; // НОВОЕ (ЛР6)
    void updateProgress(); // НОВОЕ (ЛР6)
};

#endif // MAINWINDOW_H