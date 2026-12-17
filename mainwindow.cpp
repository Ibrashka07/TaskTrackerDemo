#include "mainwindow.h"
#include "inputvalidation.h"
#include <QIntValidator>
#include <QLocale>
#include <QSpinBox>
#include "platformintegration.h"
#include "udpsyncwindow.h"
#include "trackerweather.h"
#include "taskexchange.h"
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include "filemanager.h"
#include <QHeaderView>
#include <QSqlError>
#include <QSqlRecord>
#include <QPersistentModelIndex>
#include <QSignalBlocker>
#include <utility>
#include "taskdelegate.h"   // НОВОЕ (ЛР5)
#include "progresswidget.h" // НОВОЕ (ЛР6)
#include "numericfilter.h"  // НОВОЕ (ЛР7)
// НОВОЕ (ЛР8): анимации, привязанные к фичам трекера
#include "loadingspinner.h"
#include "notificationwidget.h"
#include "edittaskdialog.h"
#include "taskimporter.h"   // НОВОЕ (ЛР9)

#include <QDateTime>   // НОВОЕ (ЛР3)
#include <QDebug>
#include <QResizeEvent> // НОВОЕ (ЛР4)
#include <QSizePolicy>  // НОВОЕ (ЛР4)
#include <QHBoxLayout>
#include <QMessageBox> // НОВОЕ (ЛР5)
#include <QShortcut>   // НОВОЕ (ЛР7)
#include <QApplication>// НОВОЕ (ЛР7)
// НОВОЕ (ЛР8)
#include <QComboBox>
#include <QEasingCurve>
#include <QParallelAnimationGroup>
#include <QPauseAnimation>
#include <QPropertyAnimation>
#include <QSequentialAnimationGroup>
#include <QScrollBar>   // НОВОЕ (ЛР8): полный тип QScrollBar для анимации прокрутки
// НОВОЕ (ЛР9): Для потока и файлов
#include <QThread>
#include <QProgressBar>
#include <QFileDialog>
#include <QCloseEvent>

namespace {
class PriorityDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override {
        auto *editor = new QSpinBox(parent);
        editor->setRange(1, 5);
        return editor;
    }
};
}

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_model(nullptr), m_view(nullptr),
    m_progressWidget(nullptr), m_numericFilter(nullptr),
    m_spinner(nullptr), m_notification(nullptr), m_editDialog(nullptr),
    m_importThread(nullptr), m_importProgress(nullptr)
{
    QString error;
    m_dbReady = m_database.open(error) && m_database.ensureSchema(error);
    setupUi();
    Q_ASSERT(m_model && m_view && m_view->model() == m_model);
    if (m_dbReady && !m_model->select()) {
        m_dbReady = false;
        error = m_model->lastError().text();
    }
    if (m_dbReady) {
        setStatus(tr("В базе SQLite: %1 задач").arg(m_database.taskCount()));
        qDebug() << "[TASKS] База открыта, задач:" << m_database.taskCount();
        setupAutoSave();
        setupThread();
    } else {
        for (auto *button : {m_addBtn.data(), m_deleteBtn.data(), m_saveBtn.data(),
                             m_settingsBtn.data(), m_importBtn.data()})
            button->setEnabled(false);
        m_taskNameInput->setEnabled(false);
        m_taskPriorityInput->setEnabled(false);
        m_view->setEnabled(false);
        m_searchInput->setEnabled(false);
        QTimer::singleShot(0, this, [this, error] { databaseError(tr("Не удалось открыть базу задач"), error); });
    }
}

MainWindow::~MainWindow()
{
    m_autoSaveTimer.stop();
    if (m_udpWindow) m_udpWindow->shutdown();
    shutdownThread(); // НОВОЕ (ЛР9): Корректно убиваем поток
    Q_ASSERT(m_view && m_model);
    if (m_view) m_view->setModel(nullptr);
    delete m_model; // Модель должна освободить ссылку до закрытия QSqlDatabase.
    m_model = nullptr;
    qDebug() << "[DESTROY] MainWindow";
}

// ============================================================
//  НОВОЕ (ЛР4): ЛОГИРОВАНИЕ РАЗМЕРА ОКНА
//  НОВОЕ (ЛР9): и корректное завершение потока при закрытии
// ============================================================
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_dbReady && m_model->isDirty() && !saveTasks(false)) {
        const auto answer = QMessageBox::question(this, tr("Завершение работы"),
            tr("Не удалось сохранить задачи. Закрыть без сохранения?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    shutdownThread();
    if (m_udpWindow) m_udpWindow->shutdown();
    QWidget::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    qDebug() << "[RESIZE] MainWindow ->" << event->size().width() << "x" << event->size().height();

    // НОВОЕ (ЛР8): спиннер живёт в правом верхнем углу рядом со статусом.
    if (m_spinner) {
        m_spinner->move(width() - m_spinner->width() - 20, 20);
    }
}

void MainWindow::setupUi()
{
    setWindowTitle("Трекер задач — ЛР №14 (JSON / XML)");
    resize(760, 750);

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(16, 16, 16, 16);
    m_rootLayout->setSpacing(10);

    m_title = new LogLabel("Управление задачами", this);
    m_rootLayout->addWidget(m_title.data());

    // ============ ФОРМА ДОБАВЛЕНИЯ (ЛР4) ============
    m_addTaskForm = new QFormLayout();
    m_addTaskForm->setContentsMargins(0, 0, 0, 0);
    m_addTaskForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_taskNameInput = new LogLineEdit(this);
    InputValidation::line(m_taskNameInput, 1000);
    m_taskNameInput->setObjectName(QStringLiteral("taskTitle"));
    m_taskNameInput->setPlaceholderText("Название задачи...");
    m_taskNameInput->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_addTaskForm->addRow("Название:", m_taskNameInput.data());

    m_taskPriorityInput = new LogLineEdit(this);
    m_taskPriorityInput->setObjectName(QStringLiteral("taskPriority"));
    auto *priorityValidator = new QIntValidator(1, 5, m_taskPriorityInput);
    priorityValidator->setLocale(QLocale::c());
    m_taskPriorityInput->setValidator(priorityValidator);
    m_taskPriorityInput->setPlaceholderText("1-5");
    m_taskPriorityInput->setMinimumWidth(50);
    m_taskPriorityInput->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    // ============ ЛР7: ВАЛИДАЦИЯ ЧЕРЕЗ eventFilter ============
    m_numericFilter = new NumericFilter(this);
    m_taskPriorityInput->installEventFilter(m_numericFilter);
    connect(m_numericFilter, &NumericFilter::inputBlocked, this, [this](const QString &reason) {
        setStatus("Заблокировано: " + reason);
        qWarning().noquote() << "[VALIDATION]" << reason;
    });

    auto *priorityRow = new QHBoxLayout();
    priorityRow->setContentsMargins(0, 0, 0, 0);
    priorityRow->addWidget(m_taskPriorityInput.data());
    priorityRow->addStretch();
    m_addTaskForm->addRow("Приоритет:", priorityRow);

    m_rootLayout->addLayout(m_addTaskForm.data());

    // ============ ЛР6 + ЛР8: ПРОГРЕСС-ВИДЖЕТ С ПУЛЬСАЦИЕЙ ============
    m_progressWidget = new ProgressWidget(this);
    auto *progressRow = new QHBoxLayout();
    progressRow->addWidget(m_progressWidget);
    progressRow->addStretch();
    m_rootLayout->addLayout(progressRow);

    // ============ ЛР5: MODEL-VIEW ============
    m_model = new QSqlTableModel(this, m_database.connection());
    if (m_dbReady) {
        m_model->setTable(QStringLiteral("tasks"));
        m_model->setSort(TaskDatabase::Id, Qt::AscendingOrder);
        m_model->setEditStrategy(QSqlTableModel::OnManualSubmit);
        m_model->setHeaderData(TaskDatabase::Title, Qt::Horizontal, tr("Задача"));
        m_model->setHeaderData(TaskDatabase::Priority, Qt::Horizontal, tr("Приоритет"));
    }
    connect(m_model, &QSqlTableModel::rowsInserted, this, &MainWindow::updateProgress);
    connect(m_model, &QSqlTableModel::rowsRemoved, this, &MainWindow::updateProgress);
    connect(m_model, &QSqlTableModel::modelReset, this, &MainWindow::updateProgress);
    connect(m_model, &QSqlTableModel::dataChanged, this, [this] {
        if (m_model->isDirty())
            setStatus(tr("Есть несохранённые правки"));
    });

    m_searchInput = new LogLineEdit(this);
    m_searchInput->setObjectName(QStringLiteral("taskSearch"));
    m_searchInput->setPlaceholderText(tr("Поиск по названию задачи…"));
    InputValidation::line(m_searchInput, 1000);
    m_searchInput->setClearButtonEnabled(true);
    m_rootLayout->addWidget(m_searchInput);
    connect(m_searchInput.data(), &QLineEdit::textChanged, this, &MainWindow::applySearch);

    m_view = new QTableView(this);
    m_view->setModel(m_model);
    m_view->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    if (m_dbReady) {
        m_view->setColumnHidden(TaskDatabase::Id, true);
        m_view->setColumnHidden(TaskDatabase::Legacy, true);
        m_view->horizontalHeader()->setSectionResizeMode(TaskDatabase::Title, QHeaderView::Stretch);
        m_view->horizontalHeader()->setSectionResizeMode(TaskDatabase::Priority, QHeaderView::ResizeToContents);
    }
    m_view->setItemDelegateForColumn(TaskDatabase::Title, new TaskDelegate(m_view));
    m_view->setItemDelegateForColumn(TaskDatabase::Priority, new PriorityDelegate(m_view));
    m_view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_rootLayout->addWidget(m_view, 1);

    // ============ ЛР4 + ЛР5: НИЖНЯЯ ПАНЕЛЬ ============
    auto *btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);

    m_addBtn      = new LogButton("Добавить", this);
    m_deleteBtn   = new LogButton("Удалить", this);
    m_saveBtn     = new LogButton("Сохранить", this);
    m_settingsBtn = new LogButton("Очистить", this);

    m_addBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_deleteBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_saveBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_settingsBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    btnRow->addWidget(m_addBtn.data());
    btnRow->addWidget(m_deleteBtn.data());
    btnRow->addWidget(m_saveBtn.data());
    btnRow->addStretch();
    btnRow->addWidget(m_settingsBtn.data());
    m_rootLayout->addLayout(btnRow);

    // ============ ЛР8: АНИМАЦИИ ============
    m_spinner = new LoadingSpinner(this);
    m_spinner->move(width() - m_spinner->width() - 20, 20);
    m_spinner->hide();

    m_notification = new NotificationWidget(this);
    m_notification->hide();

    m_editDialog = new EditTaskDialog(this);

    // Комбобокс выбора кривой
    m_easingLabel = new LogLabel("Анимация списка:", this);
    m_easingCombo = new QComboBox(this);
    m_easingCombo->addItem("Linear",     int(QEasingCurve::Linear));
    m_easingCombo->addItem("InOutQuad",  int(QEasingCurve::InOutQuad));
    m_easingCombo->addItem("OutBounce",  int(QEasingCurve::OutBounce));
    m_easingCombo->addItem("OutElastic", int(QEasingCurve::OutElastic));
    m_easingCombo->addItem("OutCubic",   int(QEasingCurve::OutCubic));

    auto *easingRow = new QHBoxLayout();
    easingRow->setContentsMargins(0, 0, 0, 0);
    easingRow->addWidget(m_easingLabel.data());
    easingRow->addWidget(m_easingCombo);
    easingRow->addStretch();
    m_rootLayout->addLayout(easingRow);

    // ============ ЛР9: ПАНЕЛЬ ИМПОРТА ============
    auto *importRow = new QHBoxLayout();
    m_importBtn       = new LogButton("Импорт из файла...", this);
    m_cancelImportBtn = new LogButton("Отмена импорта", this);
    m_cancelImportBtn->setEnabled(false);

    m_importProgress = new QProgressBar(this);
    m_importProgress->setRange(0, 100);
    m_importProgress->setValue(0);

    importRow->addWidget(m_importBtn.data());
    importRow->addWidget(m_cancelImportBtn.data());
    importRow->addWidget(m_importProgress, 1);
    m_rootLayout->addLayout(importRow);
    auto *filesBtn = new QPushButton(tr("Файловый менеджер…"), this);
    m_rootLayout->addWidget(filesBtn);
    auto *chatBtn = new QPushButton(tr("Локальный UDP-чат…"), this);
    m_rootLayout->addWidget(chatBtn);
    auto *exchangeBtn = new QPushButton(tr("Обмен задачами…"), this);
    m_rootLayout->addWidget(exchangeBtn);
    exchangeBtn->setEnabled(m_dbReady);
    auto *exchangeMenu = new QMenu(exchangeBtn);
    exchangeMenu->addAction(tr("Экспорт JSON"), this, [this] { exchangeTasks(false, false); });
    exchangeMenu->addAction(tr("Импорт JSON"), this, [this] { exchangeTasks(true, false); });
    exchangeMenu->addAction(tr("Экспорт XML"), this, [this] { exchangeTasks(false, true); });
    exchangeMenu->addAction(tr("Импорт XML"), this, [this] { exchangeTasks(true, true); });
    exchangeBtn->setMenu(exchangeMenu);
    const auto platform = PlatformIntegration::platformName();
    auto *platformBtn = new QPushButton(tr("Платформа: %1. Проверить уведомление").arg(platform), this);
    platformBtn->setObjectName(QStringLiteral("platformNotificationDemo"));
    platformBtn->setToolTip(tr("Каталог данных: %1\nРазделитель пути этой ОС: %2")
                            .arg(PlatformIntegration::nativeAppDataPath(), QString(QDir::separator())));
    m_rootLayout->addWidget(platformBtn);
    connect(platformBtn, &QPushButton::clicked, this, [this, platform] {
        const auto text = tr("Проверка уведомления (%1)").arg(platform);
        setStatus(text);
        logUserAction(text);
        m_notification->showPlatformNotification(text);
    });
    auto *weatherBtn = new QPushButton(tr("Погода…"), this);
    m_rootLayout->addWidget(weatherBtn);
    connect(weatherBtn, &QPushButton::clicked, this, [this] {
        logUserAction(tr("Открыто окно погоды"));
        if (!m_weatherWindow)
            m_weatherWindow = new TrackerWeather(this);
        m_weatherWindow->show();
        m_weatherWindow->raise();
        m_weatherWindow->activateWindow();
    });
    m_udpWindow = new UdpSyncWindow(this);
    m_udpWindow->setObjectName(QStringLiteral("trackerUdpChat"));
    connect(chatBtn, &QPushButton::clicked, this, [this] {
        logUserAction(tr("Открыт UDP-чат"));
        m_udpWindow->show();
        m_udpWindow->raise();
        m_udpWindow->activateWindow();
    });
    QTimer::singleShot(0, m_udpWindow, &UdpSyncWindow::autoStart);
    connect(filesBtn, &QPushButton::clicked, this, [this] {
        logUserAction(tr("Открыт файловый менеджер"));
        FileManager manager(this);
        manager.exec();
    });

    m_status = new LogLabel("Статус: готово", this);
    m_status->setWordWrap(true);
    m_rootLayout->addWidget(m_status.data());

    // ============ ПОДКЛЮЧЕНИЕ СИГНАЛОВ ============
    connect(m_addBtn.data(), &QPushButton::clicked, this, &MainWindow::addItem);
    connect(m_taskNameInput.data(), &QLineEdit::returnPressed, this, &MainWindow::addItem);
    connect(m_deleteBtn.data(), &QPushButton::clicked, this, &MainWindow::removeSelected);
    connect(m_settingsBtn.data(), &QPushButton::clicked, this, &MainWindow::clearAll);

    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this](const QItemSelection &, const QItemSelection &) {
                setStatus("Выбрана задача: " + m_view->currentIndex().siblingAtColumn(TaskDatabase::Title).data().toString());
            });

    connect(m_addBtn.data(), &QPushButton::clicked, this, [this]() {
        logUserAction("Добавление через кнопку");
    });

    // Старый анимированный диалог доступен отдельно; двойной щелчок редактирует ячейку.
    auto *scEdit = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_E), this);
    connect(scEdit, &QShortcut::activated, this, &MainWindow::editSelectedTask);

    // НОВОЕ (ЛР8): кнопка «Сохранить» пишет JSON и показывает подтверждение.
    connect(m_saveBtn.data(), &QPushButton::clicked, this, &MainWindow::onSave);

    // НОВОЕ (ЛР9): Кнопки импорта
    connect(m_importBtn.data(), &QPushButton::clicked, this, &MainWindow::startImportFromFile);
    connect(m_cancelImportBtn.data(), &QPushButton::clicked, this, &MainWindow::cancelImport);

    // ============ ЛР7: ГОРЯЧИЕ КЛАВИШИ ============
    auto *scSave = new QShortcut(QKeySequence::Save, this);
    scSave->setContext(Qt::ApplicationShortcut);
    connect(scSave, &QShortcut::activated, this, &MainWindow::onSave);

    auto *scNew = new QShortcut(QKeySequence::New, this);
    scNew->setContext(Qt::ApplicationShortcut);
    connect(scNew, &QShortcut::activated, this, &MainWindow::onClearAllShortcut);

    auto *scFind = new QShortcut(QKeySequence::Find, this);
    scFind->setContext(Qt::ApplicationShortcut);
    connect(scFind, &QShortcut::activated, this, &MainWindow::onFind);

    m_saveBtn->setToolTip(tr("Сохранить задачи (%1)")
                          .arg(scSave->key().toString(QKeySequence::NativeText)));
    m_searchInput->setToolTip(tr("Перейти к поиску (%1)")
                              .arg(scFind->key().toString(QKeySequence::NativeText)));
    m_settingsBtn->setToolTip(tr("Очистить список после подтверждения (%1)")
                              .arg(scNew->key().toString(QKeySequence::NativeText)));
    m_view->setToolTip(tr("Открыть окно правки выделенной задачи (%1)")
                       .arg(scEdit->key().toString(QKeySequence::NativeText)));

    m_trackedFields = { m_taskNameInput.data(), m_view, m_addBtn.data(), m_deleteBtn.data() };
    updateProgress();
}

// ============================================================
// НОВОЕ (ЛР9): НАСТРОЙКА ПОТОКА
// ============================================================
void MainWindow::setupThread()
{
    m_importThread = new QThread(this); // Управляющий объект в GUI
    m_importer = new TaskImporter();    // Воркер БЕЗ родителя

    m_importer->moveToThread(m_importThread); // Переносим в поток

    // Запуск задачи: сигнал GUI -> слот воркера (Auto => Queued)
    connect(this, &MainWindow::startImport, m_importer.data(), &TaskImporter::importFromFile);

    // Обратные сигналы: ЯВНО QueuedConnection, чтобы GUI обновлялся в своем потоке
    connect(m_importer.data(), &TaskImporter::progressChanged, this, &MainWindow::onImportProgress, Qt::QueuedConnection);
    connect(m_importer.data(), &TaskImporter::taskImported, this, &MainWindow::onTaskImported, Qt::QueuedConnection);
    connect(m_importer.data(), &TaskImporter::finished, this, &MainWindow::onImportFinished, Qt::QueuedConnection);
    connect(m_importer.data(), &TaskImporter::errorOccurred, this, &MainWindow::onImportError, Qt::QueuedConnection);
    connect(m_importer.data(), &TaskImporter::cancelled, this, &MainWindow::onImportCancelled, Qt::QueuedConnection);

    // Удаление воркера при завершении потока
    connect(m_importThread, &QThread::finished, m_importer.data(), &QObject::deleteLater);

    m_importThread->start();
    qDebug() << "[GUI] Рабочий поток запущен";
}

// ============================================================
// НОВОЕ (ЛР9): КОРРЕКТНОЕ ЗАВЕРШЕНИЕ
// ============================================================
void MainWindow::shutdownThread()
{
    if (!m_importThread) return;

    if (m_importThread->isRunning()) {
        if (m_importer) {
            m_importer->cancel(); // 1. Просим остановиться
        }
        m_importThread->quit();   // 2. Останавливаем цикл событий
        m_importThread->wait(2000); // 3. Ждем до 2 секунд
    }
    delete m_importThread;
    m_importThread = nullptr;
}

// ============================================================
// НОВОЕ (ЛР9): СЛОТЫ ИМПОРТА
// ============================================================
void MainWindow::startImportFromFile()
{
    if (!m_dbReady || m_importRunning || !saveTasks(true)) return;

    const QString path = QFileDialog::getOpenFileName(this, "Выберите файл с задачами", "", "Текстовые файлы (*.txt)");
    if (path.isEmpty()) return;

    if (m_database.taskCount() > 0) {
        const auto answer = QMessageBox::question(this, tr("Подтверждение импорта"),
            tr("Импорт заменит список задач, только если все записи пройдут проверку. Продолжить?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }
    m_pendingImport.clear(); // До успешной транзакции оставляем прежние задачи.
    m_importCancelRequested = false;
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_importProgress->setValue(0);
    m_importRunning = true;
    m_importBtn->setEnabled(false);
    m_cancelImportBtn->setEnabled(true);
    setStatus("Импорт запущен...");

    logUserAction(tr("Запущен импорт TXT"));
    emit startImport(path); // Отправляем сигнал в поток
}

void MainWindow::cancelImport()
{
    if (m_importer && m_importRunning) {
        m_importCancelRequested = true;
        m_importer->cancel(); // Потокобезопасный вызов
        setStatus("Запрошена отмена...");
    }
}

void MainWindow::onImportProgress(int percent)
{
    m_importProgress->setValue(percent);
}

void MainWindow::onTaskImported(const QString &task)
{
    m_pendingImport.append(task);
}

void MainWindow::onImportFinished(int totalTasks, qint64 elapsedMs)
{
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    if (m_importCancelRequested) {
        onImportCancelled();
        return;
    }
    QString error;
    const auto tasks = std::exchange(m_pendingImport, {});
    if (tasks.size() != totalTasks || tasks.isEmpty()) {
        setStatus(tr("Нет полного списка для импорта. База не изменена."));
        return;
    }
    if (!m_database.replaceAll(tasks, error)) {
        databaseError(tr("Импорт отменён: прежние задачи остались в базе"), error);
        return;
    }
    if (!m_model->select()) {
        databaseError(tr("Импорт записан, но таблица не обновилась"), m_model->lastError().text());
        return;
    }
    setStatus(tr("Импорт завершён: %1 задач за %2 мс").arg(totalTasks).arg(elapsedMs));
    m_notification->showAnimated(tr("Импортировано: %1").arg(totalTasks));
    logUserAction(tr("Импорт TXT завершён: %1 задач").arg(totalTasks));
    updateProgress();
}

void MainWindow::onImportError(const QString &message)
{
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_pendingImport.clear();
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);

    qWarning().noquote() << "[IMPORT]" << message;
    setStatus("Ошибка: " + message);
    QMessageBox::critical(this, "Ошибка импорта", message);
}

void MainWindow::onImportCancelled()
{
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_pendingImport.clear();
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);

    setStatus("Импорт отменен пользователем.");
    m_notification->showAnimated("Импорт отменен");
}

// ============================================================
// ЛР6 + ЛР8: прогресс + пульсация кастомного свойства
// ============================================================
void MainWindow::updateProgress()
{
    if (!m_progressWidget || !m_model) return;
    int total = m_model->rowCount();
    int completed = (total > 0) ? total - 1 : 0;
    m_progressWidget->setProgress(completed, total);
    m_progressWidget->playPulse();
}

// ============================================================
// ЛР5 + ЛР8: добавление задачи с группой анимаций и уведомлением
// ============================================================
void MainWindow::addItem()
{
    if (!m_dbReady || m_importRunning || !saveTasks(true)) return;
    const QString text = m_taskNameInput->text().trimmed();
    if (!InputValidation::required(m_taskNameInput)) {
        qWarning() << "[VALIDATION] Нет корректного названия задачи";
        setStatus("Ошибка: введите название задачи!");
        return;
    }

    const auto rawPriority = m_taskPriorityInput->text().trimmed();
    bool ok = false;
    const int priority = rawPriority.isEmpty() ? 1 : rawPriority.toInt(&ok);
    if (!rawPriority.isEmpty() && (!m_taskPriorityInput->hasAcceptableInput() || !ok || priority < 1 || priority > 5)) {
        qWarning() << "[VALIDATION] Приоритет вне диапазона 1–5";
        setStatus(tr("Приоритет должен быть от 1 до 5"));
        return;
    }
    QSqlRecord record = m_model->record();
    record.setGenerated(TaskDatabase::Id, false);
    record.setValue(TaskDatabase::Title, text);
    record.setValue(TaskDatabase::Priority, priority);
    record.setValue(TaskDatabase::Legacy, 0);
    if (!m_model->insertRecord(-1, record)) {
        databaseError(tr("Не удалось подготовить новую задачу"), m_model->lastError().text());
        return;
    }
    if (!saveTasks(true)) {
        m_model->revertAll();
        return;
    }

    m_taskNameInput->clear();
    m_taskNameInput->setFocus();
    setStatus(QString("Добавлено. Всего задач: %1").arg(m_model->rowCount()));

    auto *seq = new QSequentialAnimationGroup(this);

    QScrollBar *vsb = m_view->verticalScrollBar();

    auto *par = new QParallelAnimationGroup;

    auto *scrollToNew = new QPropertyAnimation(vsb, "value", this);
    scrollToNew->setDuration(350);
    scrollToNew->setStartValue(vsb->value());
    scrollToNew->setEndValue(vsb->maximum());
    scrollToNew->setEasingCurve(selectedEasing());

    auto *pulse = new QPropertyAnimation(m_progressWidget, "pulse", this);
    pulse->setDuration(350);
    pulse->setStartValue(1.0);
    pulse->setEndValue(1.25);
    pulse->setEasingCurve(QEasingCurve::OutQuad);

    par->addAnimation(scrollToNew);
    par->addAnimation(pulse);

    auto *pause = new QPauseAnimation(400);

    auto *scrollBack = new QPropertyAnimation(vsb, "value", this);
    scrollBack->setDuration(350);
    scrollBack->setStartValue(vsb->maximum());
    scrollBack->setEndValue(0);
    scrollBack->setEasingCurve(QEasingCurve::InOutQuad);

    seq->addAnimation(par);
    seq->addAnimation(pause);
    seq->addAnimation(scrollBack);
    seq->start(QAbstractAnimation::DeleteWhenStopped);

    m_notification->showAnimated(QString("Задача добавлена: %1").arg(text));

    logUserAction(tr("Задача добавлена"));
    updateProgress();
}

void MainWindow::removeSelected()
{
    if (!m_dbReady || m_importRunning) return;
    const QPersistentModelIndex current(m_view->currentIndex().siblingAtColumn(TaskDatabase::Title));
    if (!current.isValid()) {
        setStatus("Ничего не выбрано для удаления!");
        return;
    }
    const QString text = current.data().toString();
    auto reply = QMessageBox::question(this, "Удаление",
                                       "Удалить задачу: " + text + "?",
                                       QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        if (!current.isValid() || current.model() != m_model || m_importRunning) {
            qWarning() << "[TASKS] Удаление отменено: запись изменилась во время диалога";
            setStatus(tr("Список обновился. Выберите задачу ещё раз."));
            return;
        }
        Q_ASSERT(current.row() >= 0 && current.row() < m_model->rowCount());
        if (!m_model->removeRow(current.row())) {
            databaseError(tr("Не удалось удалить задачу"), m_model->lastError().text());
            return;
        }
        if (!saveTasks(true)) {
            m_model->revertAll();
            return;
        }
        setStatus("Задача удалена.");
        m_notification->showAnimated(QString("Задача удалена: %1").arg(text));
        logUserAction(tr("Задача удалена"));
        updateProgress();
    }
}

void MainWindow::clearAll()
{
    if (!m_dbReady || m_importRunning || m_database.taskCount() <= 0) return;
    const auto reply = QMessageBox::question(this, tr("Очистка"), tr("Удалить все задачи из базы?"),
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (reply != QMessageBox::Yes) return;
    QString error;
    if (!m_database.replaceAll({}, error)) {
        databaseError(tr("Не удалось очистить список"), error);
        return;
    }
    m_model->revertAll();
    m_model->select();
    setStatus(tr("Список очищен."));
    m_notification->showAnimated(tr("Список очищен"));
    logUserAction(tr("Список задач очищен"));
}

// ============================================================
// ЛР8: диалог правки задачи с плавным появлением (windowOpacity)
// ============================================================
void MainWindow::editSelectedTask()
{
    if (!m_dbReady || m_importRunning) return;
    const QPersistentModelIndex current(m_view->currentIndex().siblingAtColumn(TaskDatabase::Title));
    if (!current.isValid()) return;

    const QString oldText = current.data().toString();
    QString newText;
    if (m_editDialog->editTask(oldText, newText) && newText != oldText) {
        if (!current.isValid() || current.model() != m_model || m_importRunning) {
            qWarning() << "[TASKS] Правка отменена: запись изменилась во время диалога";
            setStatus(tr("Список обновился. Выберите задачу ещё раз."));
            return;
        }
        if (!m_model->setData(current, newText, Qt::EditRole)) {
            databaseError(tr("Не удалось применить правку"), m_model->lastError().text());
            return;
        }
        setStatus(QString("Задача изменена: %1").arg(newText));
        m_notification->showAnimated(QString("Задача изменена: %1").arg(newText));
        logUserAction(tr("Название задачи изменено"));
    }
}

// ============================================================
// ЛР3 + ЛР8: «Сохранение» со спиннером
// ============================================================
void MainWindow::onSave() {
    if (!m_dbReady || m_importRunning || m_spinner->spinning() || !saveTasks(true)) return;

    m_spinner->show();
    m_spinner->fadeIn(200);
    m_spinner->startSpin();
    setStatus("Сохранение...");
    logUserAction("Сохранение запущено");

    QTimer::singleShot(800, this, &MainWindow::finishSaveAnimation);
}

void MainWindow::finishSaveAnimation()
{
    m_spinner->stopSpin();
    m_spinner->fadeOut(200);
    const auto key = QKeySequence(QKeySequence::Save).toString(QKeySequence::NativeText);
    const auto message = tr("Данные сохранены (%1)").arg(key);
    setStatus(message);
    logUserAction("Сохранение завершено");
    m_notification->showPlatformNotification(message);
}

// ============================================================
// ЛР7: горячие клавиши
// ============================================================
void MainWindow::onNew() {
    const auto key = QKeySequence(QKeySequence::New).toString(QKeySequence::NativeText);
    setStatus(tr("Новая сессия (%1)").arg(key));
    logUserAction(tr("Клавиша новой сессии: %1").arg(key));
}

void MainWindow::onFind()
{
    if (m_dbReady) {
        m_searchInput->setFocus();
        m_searchInput->selectAll();
    }
}

void MainWindow::applySearch(const QString &text)
{
    if (!m_dbReady)
        return;
    if (m_model->isDirty() && !saveTasks(true)) {
        const QSignalBlocker blocker(m_searchInput);
        m_searchInput->setText(m_activeSearch);
        return;
    }
    m_activeSearch = text;
    QString pattern = QStringLiteral("*");
    // GLOB поддерживает регистровые пары для кириллицы и латиницы.
    // Экранируем управляющие символы шаблона, затем кавычки SQL.
    for (const QChar ch : text.trimmed()) {
        if (ch == '*' || ch == '?' || ch == '[' || ch == ']')
            pattern += QStringLiteral("[%1]").arg(ch);
        else if (ch.toLower() != ch.toUpper())
            pattern += QStringLiteral("[%1%2]").arg(ch.toLower(), ch.toUpper());
        else
            pattern += ch;
    }
    pattern += QLatin1Char('*');
    pattern.replace(QLatin1Char(39), QStringLiteral("''"));
    const QString escapedField = QStringLiteral("title GLOB '%1'").arg(pattern);
    m_model->setFilter(text.trimmed().isEmpty() ? QString() : escapedField);
    if (m_model->lastError().isValid()) {
        databaseError(tr("Ошибка поиска"), m_model->lastError().text());
        return;
    }
    setStatus(tr("В таблице показано: %1").arg(m_model->rowCount()));
}

void MainWindow::onClearAllShortcut() {
    clearAll();
}

// ============================================================
// ЛР3, ЛР4
// ============================================================
void MainWindow::setCompactMode() {
    m_rootLayout->setContentsMargins(4, 4, 4, 4);
    setStatus("Компактный режим.");
}

void MainWindow::setComfortableMode() {
    m_rootLayout->setContentsMargins(16, 16, 16, 16);
    setStatus("Удобный режим.");
}

void MainWindow::dumpSizePolicies() {
    qDebug() << "===== DUMP SIZE POLICIES =====";
    for (const QWidget *w : std::as_const(m_trackedFields)) {
        if (!w) continue;
        qDebug() << w->metaObject()->className()
                 << " H=" << int(w->sizePolicy().horizontalPolicy())
                 << " V=" << int(w->sizePolicy().verticalPolicy());
    }
}

void MainWindow::onAddTask() {}
void MainWindow::onDeleteTask() {}
void MainWindow::onSettings() {}

void MainWindow::databaseError(const QString &context, const QString &error)
{
    const QString detail = error.contains(QStringLiteral("UNIQUE"), Qt::CaseInsensitive)
        ? tr("Задача с таким названием уже есть.\\n%1").arg(error) : error;
    setStatus(context);
    qWarning().noquote() << "[SQLITE]" << context << detail;
    QMessageBox::warning(this, context, detail);
}

bool MainWindow::saveTasks(bool interactive)
{
    if (!m_dbReady)
        return false;
    Q_ASSERT(m_model && m_view && m_view->model() == m_model);
    if (!m_model || !m_view || m_view->model() != m_model) {
        qCritical() << "[SQLITE] Модель задач недоступна";
        return false;
    }
    if (!m_model->isDirty())
        return true;
    auto db = m_database.connection();
    const auto fail = [this, interactive](const QString &error) {
        if (interactive || !m_autoSaveFailed)
            databaseError(tr("Не удалось сохранить правки"), error);
        m_autoSaveFailed = true;
        return false;
    };
    if (!db.transaction())
        return fail(db.lastError().text());
    if (!m_model->submitAll()) {
        const auto error = m_model->lastError().text();
        db.rollback();
        // После отката перечитываем базу: в модели ранее обработанные строки могли измениться.
        m_model->revertAll();
        m_model->select();
        return fail(error);
    }
    if (!db.commit()) {
        const auto error = db.lastError().text();
        db.rollback();
        m_model->select();
        return fail(error);
    }
    m_autoSaveFailed = false;
    qInfo().noquote() << "[SQLITE] сохранено:" << m_database.taskCount();
    return true;
}

void MainWindow::setupAutoSave()
{
    m_autoSaveTimer.setInterval(60000);
    connect(&m_autoSaveTimer, &QTimer::timeout, this, [this] {
        if (!m_importRunning && m_model->isDirty() && saveTasks(false))
            setStatus(tr("Автосохранение: %1").arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
    });
    m_autoSaveTimer.start();
}

void MainWindow::logUserAction(const QString &action) {
    qDebug().noquote() << "[USER ACTION]" << action;
}

void MainWindow::setStatus(const QString &text) {
    if (!m_status.isNull()) m_status->setText(text);
}

void MainWindow::moveMovableWidget() {}
void MainWindow::deletePanel() {}
void MainWindow::demoDetaching() {}

// ============================================================
// ЛР8: вспомогалка — выбранная кривая
// ============================================================
QEasingCurve MainWindow::selectedEasing() const
{
    return QEasingCurve(static_cast<QEasingCurve::Type>(
        m_easingCombo->currentData().toInt()));
}

void MainWindow::exchangeTasks(bool importing, bool xml)
{
    using namespace TaskExchange;
    if (!m_dbReady) return;
    if (m_importRunning) {
        QMessageBox::information(this, tr("Обмен задачами"), tr("Дождитесь окончания текущего импорта."));
        return;
    }
    const auto folder = directory();
    if (folder.isEmpty()) {
        QMessageBox::warning(this, tr("Обмен задачами"), tr("Не удалось создать папку экспорта."));
        return;
    }
    const auto format = xml ? Format::Xml : Format::Json;
    const auto label = xml ? QStringLiteral("XML") : QStringLiteral("JSON");
    const auto suffix = xml ? QStringLiteral("xml") : QStringLiteral("json");
    const auto filter = QStringLiteral("%1 (*.%2)").arg(label, suffix);
    auto path = importing
        ? QFileDialog::getOpenFileName(this, tr("Импорт %1").arg(label), folder, filter)
        : QFileDialog::getSaveFileName(this, tr("Экспорт %1").arg(label),
              QDir(folder).filePath(QStringLiteral("tasks.%1").arg(suffix)), filter);
    if (path.isEmpty()) return;
    QString error;
    Records records;
    if (!importing) {
        if (QFileInfo(path).suffix().isEmpty()) path += QLatin1Char('.') + suffix;
        if (!saveTasks(true)) return;
        if (!readAll(m_database.connection(), records, error)) {
            qWarning().noquote() << "[EXPORT]" << label << error;
            QMessageBox::warning(this, tr("Экспорт не выполнен"), error);
            return;
        }
        const auto data = encode(records, format);
        if (data.isEmpty() || !save(path, data, error)) {
            qWarning().noquote() << "[EXPORT]" << label << "Файл не записан:" << error;
            QMessageBox::warning(this, tr("Экспорт не выполнен"),
                error.isEmpty() ? tr("Название задачи содержит символ, недопустимый в XML.") : error);
            return;
        }
        qDebug() << "[EXPORT]" << label << "задач:" << records.size();
        setStatus(tr("Экспорт %1: %2 задач, %3 байт.").arg(label).arg(records.size()).arg(data.size()));
        return;
    }
    QByteArray bytes;
    if (!load(path, bytes, error) || !decode(bytes, format, records, error)) {
        qWarning().noquote() << "[IMPORT]" << label << error;
        QMessageBox::warning(this, tr("Импорт не выполнен"), error);
        return;
    }
    if (QMessageBox::question(this, tr("Заменить задачи?"),
        tr("Файл содержит %1 задач. Импорт заменит весь текущий список, включая скрытые фильтром задачи. "
           "Если нужен резервный файл, сначала сделайте экспорт. Продолжить?").arg(records.size()),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    // Keep unsaved table edits intact if the replacement fails.
    if (!replaceAll(m_database.connection(), records, error)) {
        QMessageBox::warning(this, tr("Импорт отменён: база не изменилась"), error);
        return;
    }
    m_model->revertAll();
    applySearch(QString());
    m_searchInput->clear();
    if (!m_model->select()) {
        databaseError(tr("Импорт записан, но таблица не обновилась"), m_model->lastError().text());
        return;
    }
    updateProgress();
    qDebug() << "[IMPORT]" << label << "восстановлено задач:" << records.size();
    setStatus(tr("Импорт %1: восстановлено %2 задач.").arg(label).arg(records.size()));
}
