#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QWidget>
#include <QPointer>
#include <QVBoxLayout>
#include <QTimer>          // НОВОЕ (ЛР3): таймер автосохранения
#include <QFormLayout>     // НОВОЕ (ЛР4): адаптивная форма
#include <QTableView>       // НОВОЕ (ЛР5): View для списка
#include <QSqlTableModel>// НОВОЕ (ЛР5): Модель данных
#include "taskexchange.h"
#include "widgets.h"
#include "taskdatabase.h"
#include "numericfilter.h" // НОВОЕ (ЛР7): фильтр для цифр

// НОВОЕ (ЛР8): forward declaration классов анимаций
class LoadingSpinner;
class NotificationWidget;
class EditTaskDialog;

// НОВОЕ (ЛР9): forward declaration классов многопоточности
class QThread;
class TaskImporter;
class UdpSyncWindow;
class TaskDownload;
class QComboBox;
class QCheckBox;
class QDateEdit;
class QProgressBar;
class QCloseEvent;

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
    // НОВОЕ (ЛР9): корректное завершение потока при закрытии окна
    void closeEvent(QCloseEvent *event) override;

signals:
    // НОВОЕ (ЛР9): сигнал для запуска задачи в рабочем потоке (QueuedConnection)
    void startImport(const QString &path);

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

    // НОВОЕ (ЛР8): слоты, привязанные к реальным действиям трекера
    void editSelectedTask();   // Ctrl+E: альтернативный диалог с анимацией
    void finishSaveAnimation();// завершение анимации сохранения -> уведомление

    // НОВОЕ (ЛР9): слоты для работы с импортом в фоне
    void startImportFromFile(); // Выбор файла и запуск
    void cancelImport();        // Отмена
    void onImportProgress(int percent); // Обновление ProgressBar
    void onTaskImported(const QString &task); // Добавление в модель
    void onImportFinished(int totalTasks, qint64 elapsedMs); // Завершение
    void onImportError(const QString &message); // Ошибка
    void onImportCancelled(); // Отмена со стороны воркера

private:
    void setupUi();
    void exchangeTasks(bool importing, bool xml);
    void applySearch(const QString &text);
    QPointer<LogLineEdit> m_searchInput;
    QString m_activeSearch;
    bool saveTasks(bool interactive);
    void databaseError(const QString &context, const QString &error);
    TaskDatabase m_database;
    bool m_dbReady = false;
    QStringList m_pendingImport;
    bool m_autoSaveFailed = false;
    void setStatus(const QString &text);
    void startLinkImport();
    void previewLinkImport(const QByteArray &bytes);
    void setupAutoSave();      // (ЛР3)
    void logUserAction(const QString &action); // (ЛР3)
    void updateProgress();     // (ЛР6+ЛР8: пульс)

    // НОВОЕ (ЛР9): Настройка и очистка потока
    void setupThread();
    void shutdownThread();

    QPointer<QVBoxLayout> m_rootLayout;
    QPointer<QFormLayout> m_addTaskForm;
    QPointer<LogLineEdit> m_taskNameInput;
    QPointer<LogLineEdit> m_taskPriorityInput;

    QPointer<LogLabel> m_title;
    QPointer<LogLabel> m_status;

    // НОВОЕ (ЛР5): Заменяем старую панель на Модель и View
    QSqlTableModel *m_model;
    QTableView     *m_view;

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

    // ============================================================
    // НОВОЕ (ЛР8): элементы анимаций, привязанные к реальным фичам
    // ============================================================
    LoadingSpinner     *m_spinner = nullptr;        // индикатор «сохранения»
    NotificationWidget *m_notification = nullptr;   // «Задача добавлена» и т.п.
    EditTaskDialog     *m_editDialog = nullptr;     // правка задачи с fade
    QComboBox *m_statusFilter = nullptr;
    QCheckBox *m_hasDueDate = nullptr;
    QDateEdit *m_dueDate = nullptr;

    // ============================================================
    // НОВОЕ (ЛР9): Многопоточность
    // ============================================================
    QThread *m_importThread = nullptr;
    QPointer<TaskImporter> m_importer; // QPointer защищает от висячих указателей
    QProgressBar *m_importProgress = nullptr;
    QPointer<LogButton> m_importBtn;
    QPointer<LogButton> m_cancelImportBtn;
    UdpSyncWindow *m_udpWindow = nullptr;
    TaskDownload *m_download = nullptr;
    bool m_importRunning = false;
    bool m_importCancelRequested = false;
};

#endif // MAINWINDOW_H
