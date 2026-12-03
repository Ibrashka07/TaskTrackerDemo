#include "mainwindow.h"
#include "taskdelegate.h" // НОВОЕ (ЛР5)
#include "progresswidget.h" // НОВОЕ (ЛР6)

#include <QDateTime>
#include <QDebug>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QMessageBox> // НОВОЕ (ЛР5): для подтверждения удаления

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_model(nullptr), m_view(nullptr), m_progressWidget(nullptr)
{
    setupUi();
    setupAutoSave();
}

MainWindow::~MainWindow()
{
    m_autoSaveTimer.stop();
    qDebug() << "[DESTROY] MainWindow";
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    qDebug() << "[RESIZE] MainWindow ->" << event->size().width() << "x" << event->size().height();
}

void MainWindow::setupUi()
{
    setWindowTitle("Трекер задач: ЛР6 (QPainter)");
    resize(700, 600);
    setObjectName("MainWindow");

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
    m_taskPriorityInput->setValidator(new QIntValidator(1, 5, m_taskPriorityInput.data()));
    m_taskPriorityInput->setMinimumWidth(50);
    m_taskPriorityInput->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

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

    // Привязываем обновление прогресса к изменениям в модели
    connect(m_model, &QStringListModel::rowsInserted, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::rowsRemoved, this, &MainWindow::updateProgress);
    connect(m_model, &QStringListModel::modelReset, this, &MainWindow::updateProgress);

    // ============================================================
    // НОВОЕ (ЛР5): MODEL-VIEW ВМЕСТО ПАНЕЛИ ЗАДАЧ
    // ============================================================
    // ЗАЩИТА: Создаем МОДЕЛЬ (источник данных) и наполняем её.
    m_model = new QStringListModel(this);
    m_model->setStringList({"Купить молоко", "Сделать ЛР5", "Позвонить маме"});

    // ЗАЩИТА: Создаем VIEW и привязываем к модели.
    m_view = new QListView(this);
    m_view->setModel(m_model);
    m_view->setSelectionMode(QAbstractItemView::SingleSelection);
    // Разрешаем редактирование ТОЛЬКО по двойному клику.
    m_view->setEditTriggers(QAbstractItemView::DoubleClicked);
    // Подключаем наш кастомный делегат (ЛР5).
    m_view->setItemDelegate(new TaskDelegate(m_view));

    // View забирает всё свободное место (адаптивность ЛР4).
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
    m_settingsBtn = new LogButton("Очистить", this); // Переименовали в Очистить для ЛР5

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
    // ПОДКЛЮЧЕНИЕ СИГНАЛОВ (ЛР4 + ЛР5)
    // ============================================================
    // Кнопка "Добавить" вызывает наш новый слот addItem() из ЛР5.
    connect(m_addBtn.data(), &QPushButton::clicked, this, &MainWindow::addItem);
    connect(m_taskNameInput.data(), &QLineEdit::returnPressed, this, &MainWindow::addItem); // Enter
    connect(m_deleteBtn.data(), &QPushButton::clicked, this, &MainWindow::removeSelected);
    connect(m_settingsBtn.data(), &QPushButton::clicked, this, &MainWindow::clearAll);

    // Обновляем статус при выделении задачи
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, [this](const QItemSelection &, const QItemSelection &) {
                setStatus("Выбрана задача: " + m_view->currentIndex().data().toString());
            });

    // Логирование (ЛР3)
    connect(m_addBtn.data(), &QPushButton::clicked, this, [this]() {
        logUserAction("Добавление через кнопку");
    });

    m_trackedFields = { m_taskNameInput.data(), m_view, m_addBtn.data(), m_deleteBtn.data() };

    // Первичное обновление прогресса
    updateProgress();
}

// ============================================================
// НОВОЕ (ЛР6): Обновление прогресс-бара
// ============================================================
void MainWindow::updateProgress()
{
    if (!m_progressWidget) return;

    int total = m_model->rowCount();
    // Для демонстрации: считаем, что все задачи выполнены, кроме последней.
    // В реальном проекте здесь была бы логика проверки выполненных задач.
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

    // ЗАЩИТА: Изменяем МОДЕЛЬ, а не view. View обновится сам.
    const int row = m_model->rowCount();
    m_model->insertRow(row);
    m_model->setData(m_model->index(row, 0), text, Qt::EditRole);

    m_taskNameInput->clear();
    m_taskNameInput->setFocus();
    setStatus(QString("Добавлено. Всего задач: %1").arg(m_model->rowCount()));

    updateProgress(); // ЛР6
}

void MainWindow::removeSelected()
{
    const QModelIndex current = m_view->currentIndex();
    if (!current.isValid()) {
        setStatus("Ничего не выбрано для удаления!");
        return;
    }

    // НОВОЕ (ЛР5): Подтверждение удаления через QMessageBox
    auto reply = QMessageBox::question(this, "Удаление",
                                       "Удалить задачу: " + current.data().toString() + "?",
                                       QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        // ЗАЩИТА: Удаляем строку ИЗ МОДЕЛИ. View перерисуется сам.
        m_model->removeRow(current.row());
        setStatus("Задача удалена.");

        updateProgress(); // ЛР6
    }
}

void MainWindow::clearAll()
{
    if (m_model->rowCount() == 0) return;

    // НОВОЕ (ЛР5): Подтверждение очистки
    auto reply = QMessageBox::question(this, "Очистка",
                                       "Удалить ВСЕ задачи?",
                                       QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
        m_model->setStringList({}); // Очистка модели
        setStatus("Список очищен.");

        updateProgress(); // ЛР6
    }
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

void MainWindow::onAddTask() {} // (Устарело, заменено на addItem)
void MainWindow::onDeleteTask() {}
void MainWindow::onSave() {}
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

// Заглушки для старых слотов ЛР2 (чтобы не удалять их из header,
// хотя мы убрали их из интерфейса)
void MainWindow::moveMovableWidget() {}
void MainWindow::deletePanel() {}
void MainWindow::demoDetaching() {}