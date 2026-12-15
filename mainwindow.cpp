#include "mainwindow.h"
#include "taskstorage.h"
#include "filemanager.h"
#include <QFileInfo>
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

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_model(nullptr), m_view(nullptr),
    m_progressWidget(nullptr), m_numericFilter(nullptr),
    m_spinner(nullptr), m_notification(nullptr), m_editDialog(nullptr),
    m_importThread(nullptr), m_importProgress(nullptr)
{
    setupUi();
    const auto dirty = [this] { m_tasksDirty = true; };
    connect(m_model, &QStringListModel::rowsInserted, this, dirty);
    connect(m_model, &QStringListModel::rowsRemoved, this, dirty);
    connect(m_model, &QStringListModel::dataChanged, this, dirty);
    connect(m_model, &QStringListModel::modelReset, this, dirty);
    loadTasks();
    setupAutoSave();   // (ЛР3)
    setupThread();     // НОВОЕ (ЛР9)
}

MainWindow::~MainWindow()
{
    m_autoSaveTimer.stop();
    shutdownThread(); // НОВОЕ (ЛР9): Корректно убиваем поток
    qDebug() << "[DESTROY] MainWindow";
}

// ============================================================
//  НОВОЕ (ЛР4): ЛОГИРОВАНИЕ РАЗМЕРА ОКНА
//  НОВОЕ (ЛР9): и корректное завершение потока при закрытии
// ============================================================
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_tasksDirty && !saveTasks(false)) {
        const auto answer = QMessageBox::question(this, tr("Завершение работы"),
            m_storageBlocked ? tr("Файл задач не прочитан. Закрыть без сохранения, оставив файл без изменений?")
                             : tr("Не удалось сохранить задачи. Закрыть без сохранения?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            event->ignore();
            return;
        }
    }
    shutdownThread();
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
    setWindowTitle("Трекер задач — ЛР №10");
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
    m_taskNameInput->setPlaceholderText("Название задачи...");
    m_taskNameInput->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_addTaskForm->addRow("Название:", m_taskNameInput.data());

    m_taskPriorityInput = new LogLineEdit(this);
    m_taskPriorityInput->setPlaceholderText("1-5");
    m_taskPriorityInput->setMinimumWidth(50);
    m_taskPriorityInput->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    // ============ ЛР7: ВАЛИДАЦИЯ ЧЕРЕЗ eventFilter ============
    m_numericFilter = new NumericFilter(this);
    m_taskPriorityInput->installEventFilter(m_numericFilter);
    connect(m_numericFilter, &NumericFilter::inputBlocked, this, [this](const QString &reason) {
        setStatus("Заблокировано: " + reason);
        logUserAction("Попытка ввода: " + reason);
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
    m_model = new QStringListModel(this);
    m_model->setStringList({"Купить молоко", "Сделать ЛР9", "Позвонить маме"});

    connect(m_model, &QStringListModel::rowsInserted, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::rowsRemoved, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::modelReset, this, &MainWindow::updateProgress);

    m_view = new QListView(this);
    m_view->setModel(m_model);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::NoEditTriggers); // редактирование через наш диалог
    m_view->setItemDelegate(new TaskDelegate(m_view));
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
    m_snapshotBtn     = new LogButton("Снимок (QMutex)", this);
    m_cancelImportBtn->setEnabled(false);
    m_snapshotBtn->setEnabled(false);

    m_importProgress = new QProgressBar(this);
    m_importProgress->setRange(0, 100);
    m_importProgress->setValue(0);

    importRow->addWidget(m_importBtn.data());
    importRow->addWidget(m_cancelImportBtn.data());
    importRow->addWidget(m_snapshotBtn.data());
    importRow->addWidget(m_importProgress, 1);
    m_rootLayout->addLayout(importRow);
    auto *filesBtn = new QPushButton(tr("Файловый менеджер…"), this);
    m_rootLayout->addWidget(filesBtn);
    connect(filesBtn, &QPushButton::clicked, this, [this] {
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
                setStatus("Выбрана задача: " + m_view->currentIndex().data().toString());
            });

    connect(m_addBtn.data(), &QPushButton::clicked, this, [this]() {
        logUserAction("Добавление через кнопку");
    });

    // НОВОЕ (ЛР8): двойной клик по задаче -> диалог правки с плавным появлением.
    connect(m_view, &QListView::doubleClicked, this, &MainWindow::editSelectedTask);

    // НОВОЕ (ЛР8): кнопка «Сохранить» пишет JSON и показывает подтверждение.
    connect(m_saveBtn.data(), &QPushButton::clicked, this, &MainWindow::onSave);

    // НОВОЕ (ЛР9): Кнопки импорта
    connect(m_importBtn.data(), &QPushButton::clicked, this, &MainWindow::startImportFromFile);
    connect(m_cancelImportBtn.data(), &QPushButton::clicked, this, &MainWindow::cancelImport);
    connect(m_snapshotBtn.data(), &QPushButton::clicked, this, &MainWindow::showImportedSnapshot);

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
    if (m_importRunning) return;

    const QString path = QFileDialog::getOpenFileName(this, "Выберите файл с задачами", "", "Текстовые файлы (*.txt)");
    if (path.isEmpty()) return;

    m_model->setStringList({}); // Очищаем перед импортом
    m_importProgress->setValue(0);
    m_importRunning = true;
    m_importBtn->setEnabled(false);
    m_cancelImportBtn->setEnabled(true);
    m_snapshotBtn->setEnabled(true);
    setStatus("Импорт запущен...");

    emit startImport(path); // Отправляем сигнал в поток
}

void MainWindow::cancelImport()
{
    if (m_importer) {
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
    // Добавляем задачу в модель прямо в GUI-потоке
    int row = m_model->rowCount();
    m_model->insertRow(row);
    m_model->setData(m_model->index(row, 0), task, Qt::EditRole);
}

void MainWindow::onImportFinished(int totalTasks, qint64 elapsedMs)
{
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);
    m_snapshotBtn->setEnabled(false);

    setStatus(QString("Импорт завершен: %1 задач за %2 мс").arg(totalTasks).arg(elapsedMs));
    m_notification->showAnimated(QString("Импортировано: %1").arg(totalTasks));
    updateProgress();
}

void MainWindow::onImportError(const QString &message)
{
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);
    m_snapshotBtn->setEnabled(false);

    setStatus("Ошибка: " + message);
    QMessageBox::critical(this, "Ошибка импорта", message);
}

void MainWindow::onImportCancelled()
{
    m_importRunning = false;
    m_importBtn->setEnabled(true);
    m_cancelImportBtn->setEnabled(false);
    m_snapshotBtn->setEnabled(false);

    setStatus("Импорт отменен пользователем.");
    m_notification->showAnimated("Импорт отменен");
}

void MainWindow::showImportedSnapshot()
{
    if (!m_importer) return;

    // НОВОЕ (ЛР9): потокобезопасно забираем данные под QMutex
    QStringList snapshot = m_importer->currentTasks();
    QMessageBox::information(this, "Снимок из потока",
                             QString("Прочитано на данный момент: %1 задач.\nПервая задача: %2")
                                 .arg(snapshot.size())
                                 .arg(snapshot.isEmpty() ? "нет" : snapshot.first()));
}

// ============================================================
// ЛР6 + ЛР8: прогресс + пульсация кастомного свойства
// ============================================================
void MainWindow::updateProgress()
{
    if (!m_progressWidget) return;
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
    const QString text = m_taskNameInput->text().trimmed();
    if (text.isEmpty()) {
        setStatus("Ошибка: введите название задачи!");
        return;
    }

    const int row = m_model->rowCount();
    m_model->insertRow(row);
    m_model->setData(m_model->index(row, 0), text, Qt::EditRole);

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

    logUserAction("Задача добавлена: " + text);
    updateProgress();
}

void MainWindow::removeSelected()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid()) {
        setStatus("Ничего не выбрано для удаления!");
        return;
    }
    const QString text = current.data().toString();
    auto reply = QMessageBox::question(this, "Удаление",
                                       "Удалить задачу: " + text + "?",
                                       QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        m_model->removeRow(current.row());
        setStatus("Задача удалена.");
        m_notification->showAnimated(QString("Задача удалена: %1").arg(text));
        logUserAction("Задача удалена: " + text);
        updateProgress();
    }
}

void MainWindow::clearAll()
{
    if (m_model->rowCount() == 0) return;
    auto reply = QMessageBox::question(this, "Очистка",
                                       "Удалить ВСЕ задачи?",
                                       QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        const int count = m_model->rowCount();
        m_model->setStringList({});
        setStatus("Список очищен.");
        m_notification->showAnimated(QString("Список очищен (удалено: %1)").arg(count));
        logUserAction("Список очищен");
        updateProgress();
    }
}

// ============================================================
// ЛР8: диалог правки задачи с плавным появлением (windowOpacity)
// ============================================================
void MainWindow::editSelectedTask()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid()) return;

    const QString oldText = current.data().toString();
    QString newText;
    if (m_editDialog->editTask(oldText, newText) && newText != oldText) {
        m_model->setData(current, newText, Qt::EditRole);
        setStatus(QString("Задача изменена: %1").arg(newText));
        m_notification->showAnimated(QString("Задача изменена: %1").arg(newText));
        logUserAction("Задача изменена: " + oldText + " -> " + newText);
    }
}

// ============================================================
// ЛР3 + ЛР8: «Сохранение» со спиннером
// ============================================================
void MainWindow::onSave() {
    if (m_spinner->spinning() || !saveTasks(true)) return;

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
    setStatus("Данные сохранены (Ctrl+S)");
    logUserAction("Сохранение завершено");
    m_notification->showAnimated("Данные сохранены (Ctrl+S)");
}

// ============================================================
// ЛР7: горячие клавиши
// ============================================================
void MainWindow::onNew() {
    setStatus("Новая сессия (Ctrl+N)");
    logUserAction("Глобальная клавиша Ctrl+N");
}

void MainWindow::onFind() {
    setStatus("Поиск задач (Ctrl+F)");
    logUserAction("Глобальная клавиша Ctrl+F");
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

void MainWindow::loadTasks()
{
    const auto path = TaskStorage::path();
    const QFileInfo info(path);
    const QFileInfo parent(info.absolutePath());
    if (!path.isEmpty() && !info.exists() && !info.isSymLink()
        && (!parent.exists() || (parent.isReadable() && parent.isExecutable()))) {
        setStatus(tr("Первый запуск: список сохранится в JSON."));
        return;
    }
    QStringList tasks;
    QString error;
    if (TaskStorage::load(path, tasks, error)) {
        m_model->setStringList(tasks);
        m_tasksDirty = false;
        setStatus(tr("Восстановлено задач: %1").arg(tasks.size()));
        qInfo().noquote() << "[JSON] восстановление:" << path << tasks.size();
    } else {
        m_storageBlocked = true;
        QTimer::singleShot(0, this, [this, error] {
            QMessageBox::warning(this, tr("Не удалось загрузить задачи"),
                error + tr("\nИсходный файл не будет перезаписан автоматически."));
        });
    }
}

bool MainWindow::saveTasks(bool interactive)
{
    if (m_storageBlocked) {
        if (!interactive || QMessageBox::question(this, tr("Заменить файл задач?"),
            tr("Существующий JSON не удалось прочитать. Заменить его текущим списком?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
    }
    QString error;
    const auto path = TaskStorage::path();
    if (!TaskStorage::save(path, m_model->stringList(), error)) {
        setStatus(error);
        qWarning().noquote() << "[JSON]" << error;
        if (interactive || !m_autoSaveFailed)
            QMessageBox::warning(this, tr("Ошибка сохранения задач"), error);
        m_autoSaveFailed = true;
        return false;
    }
    m_autoSaveFailed = false;
    m_tasksDirty = false;
    m_storageBlocked = false;
    qInfo().noquote() << "[JSON] сохранено:" << path << m_model->rowCount();
    return true;
}

void MainWindow::setupAutoSave()
{
    m_autoSaveTimer.setInterval(60000);
    connect(&m_autoSaveTimer, &QTimer::timeout, this, [this] {
        if (m_tasksDirty && saveTasks(false))
            setStatus(tr("Автосохранение: %1").arg(QDateTime::currentDateTime().toString("HH:mm:ss")));
    });
    m_autoSaveTimer.start();
}

void MainWindow::logUserAction(const QString &action) {
    const QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
    qDebug() << "[USER ACTION]" << timestamp << action;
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