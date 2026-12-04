#include "mainwindow.h"
#include "taskdelegate.h" // НОВОЕ (ЛР5)
#include "progresswidget.h" // НОВОЕ (ЛР6)
#include "numericfilter.h" // НОВОЕ (ЛР7)

#include <QDateTime>   // НОВОЕ (ЛР3): метка времени для логов
#include <QDebug>
#include <QResizeEvent> // НОВОЕ (ЛР4)
#include <QSizePolicy>  // НОВОЕ (ЛР4)
#include <QHBoxLayout>
#include <QIntValidator>
#include <QMessageBox> // НОВОЕ (ЛР5): для подтверждения удаления
#include <QShortcut>   // НОВОЕ (ЛР7): для горячих клавиш
#include <QApplication>// НОВОЕ (ЛР7): для qApp (в будущем)

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_model(nullptr), m_view(nullptr), m_progressWidget(nullptr), m_numericFilter(nullptr)
{
    setupUi();
    // НОВОЕ (ЛР3): после построения интерфейса запускаем автосохранение.
    setupAutoSave();
}

MainWindow::~MainWindow()
{
    // НОВОЕ (ЛР3): явно останавливаем таймер перед уничтожением окна.
    m_autoSaveTimer.stop();
    qDebug() << "[DESTROY] MainWindow";
}

// ============================================================
//  НОВОЕ (ЛР4): ЛОГИРОВАНИЕ РАЗМЕРА ОКНА
// ============================================================
void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    qDebug() << "[RESIZE] MainWindow ->" << event->size().width() << "x" << event->size().height();
}

void MainWindow::setupUi()
{
    setWindowTitle("Трекер задач: ЛР7 (События)");
    resize(700, 600);
    setObjectName("MainWindow");

    // НОВОЕ (ЛР4): Корневой Layout с отступами
    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(16, 16, 16, 16);
    m_rootLayout->setSpacing(10);

    m_title = new LogLabel("Управление задачами", this);
    m_rootLayout->addWidget(m_title.data());

    // ============================================================
    // ФОРМА ДОБАВЛЕНИЯ (ЛР4)
    // ============================================================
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

    // ============================================================
    // НОВОЕ (ЛР7): ВАЛИДАЦИЯ ЧЕРЕЗ eventFilter
    // ============================================================
    // ЗАЩИТА: Создаем фильтр и устанавливаем его на поле "Приоритет".
    // Теперь все события клавиатуры для этого поля сначала идут в фильтр.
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

    // ============================================================
    // НОВОЕ (ЛР6): КАСТОМНЫЙ ВИДЖЕТ (QPainter)
    // ============================================================
    m_progressWidget = new ProgressWidget(this);
    auto *progressRow = new QHBoxLayout();
    progressRow->addWidget(m_progressWidget);
    progressRow->addStretch(); // Прижимаем виджет влево
    m_rootLayout->addLayout(progressRow);

    // ============================================================
    // НОВОЕ (ЛР5): MODEL-VIEW ВМЕСТО ПАНЕЛИ ЗАДАЧ
    // ============================================================
    m_model = new QStringListModel(this);
    m_model->setStringList({"Купить молоко", "Сделать ЛР5", "Позвонить маме"});

    // Привязываем обновление прогресса к изменениям в модели
    connect(m_model, &QStringListModel::rowsInserted, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::rowsRemoved, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::modelReset, this, &MainWindow::updateProgress);

    m_view = new QListView(this);
    m_view->setModel(m_model);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked);
    m_view->setItemDelegate(new TaskDelegate(m_view));
    m_view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_rootLayout->addWidget(m_view, 1);

    // ============================================================
    // НИЖНЯЯ ПАНЕЛЬ КНОПОК (ЛР4 + ЛР5)
    // ============================================================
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

    m_status = new LogLabel("Статус: готово", this);
    m_status->setWordWrap(true);
    m_rootLayout->addWidget(m_status.data());

    // ============================================================
    // ПОДКЛЮЧЕНИЕ СИГНАЛОВ
    // ============================================================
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

    // ============================================================
    // НОВОЕ (ЛР7): ГЛОБАЛЬНЫЕ ГОРЯЧИЕ КЛАВИШИ
    // ============================================================
    // ЗАЩИТА: QShortcut с контекстом ApplicationShortcut работает в любом месте приложения,
    // независимо от того, где находится фокус.

    // 1. Ctrl+S (Сохранить)
    auto *scSave = new QShortcut(QKeySequence::Save, this);
    scSave->setContext(Qt::ApplicationShortcut);
    connect(scSave, &QShortcut::activated, this, &MainWindow::onSave);

    // 2. Ctrl+N (Новый)
    auto *scNew = new QShortcut(QKeySequence::New, this);
    scNew->setContext(Qt::ApplicationShortcut);
    connect(scNew, &QShortcut::activated, this, &MainWindow::onClearAllShortcut);

    // 3. Ctrl+F (Поиск)
    auto *scFind = new QShortcut(QKeySequence::Find, this);
    scFind->setContext(Qt::ApplicationShortcut);
    connect(scFind, &QShortcut::activated, this, &MainWindow::onFind);

    m_trackedFields = { m_taskNameInput.data(), m_view, m_addBtn.data(), m_deleteBtn.data() };
    updateProgress();
}

// ============================================================
// НОВОЕ (ЛР6): Обновление прогресс-бара
// ============================================================
void MainWindow::updateProgress()
{
    if (!m_progressWidget) return;
    int total = m_model->rowCount();
    int completed = (total > 0) ? total - 1 : 0;
    m_progressWidget->setProgress(completed, total);
}

// ============================================================
// НОВОЕ (ЛР5): CRUD ОПЕРАЦИИ
// ============================================================
void MainWindow::addItem()
{
    const QString text = m_taskNameInput->text().trimmed();
    if (text.isEmpty()) {
        setStatus("Ошибка: введите название задачи!");
        return;
    }
    // ЗАЩИТА: Изменяем МОДЕЛЬ, а не view.
    const int row = m_model->rowCount();
    m_model->insertRow(row);
    m_model->setData(m_model->index(row, 0), text, Qt::EditRole);
    m_taskNameInput->clear();
    m_taskNameInput->setFocus();
    setStatus(QString("Добавлено. Всего задач: %1").arg(m_model->rowCount()));
    updateProgress();
}

void MainWindow::removeSelected()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid()) {
        setStatus("Ничего не выбрано для удаления!");
        return;
    }
    auto reply = QMessageBox::question(this, "Удаление",
                                       "Удалить задачу: " + current.data().toString() + "?",
                                       QMessageBox::Yes | QMessageBox::No);
    if (reply == QMessageBox::Yes) {
        m_model->removeRow(current.row());
        setStatus("Задача удалена.");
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
        m_model->setStringList({});
        setStatus("Список очищен.");
        updateProgress();
    }
}

// ============================================================
// НОВОЕ (ЛР7): СЛОТЫ ДЛЯ ГОРЯЧИХ КЛАВИШ
// ============================================================
void MainWindow::onSave() {
    setStatus("Данные сохранены (Ctrl+S)");
    logUserAction("Глобальная клавиша Ctrl+S");
}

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
// ОСТАЛЬНЫЕ МЕТОДЫ (ЛР3, ЛР4) БЕЗ ИЗМЕНЕНИЙ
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

void MainWindow::setupAutoSave() {
    m_autoSaveTimer.setInterval(60000);
    connect(&m_autoSaveTimer, &QTimer::timeout, this, [this]() {
        const QString timestamp = QDateTime::currentDateTime().toString("hh:mm:ss");
        qDebug() << "[AUTOSAVE]" << timestamp << "Автосохранение данных...";
        setStatus(QString("Автосохранение выполнено в %1").arg(timestamp));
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