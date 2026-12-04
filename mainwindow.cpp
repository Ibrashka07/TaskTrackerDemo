#include "mainwindow.h"
#include "taskdelegate.h"   // НОВОЕ (ЛР5)
#include "progresswidget.h" // НОВОЕ (ЛР6)
#include "numericfilter.h"  // НОВОЕ (ЛР7)
// НОВОЕ (ЛР8): анимации, привязанные к фичам трекера
#include "loadingspinner.h"
#include "notificationwidget.h"
#include "edittaskdialog.h"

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

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent), m_model(nullptr), m_view(nullptr),
    m_progressWidget(nullptr), m_numericFilter(nullptr),
    m_spinner(nullptr), m_notification(nullptr), m_editDialog(nullptr)
{
    setupUi();
    setupAutoSave();   // (ЛР3)
}

MainWindow::~MainWindow()
{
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

    // НОВОЕ (ЛР8): спиннер живёт в правом верхнем углу рядом со статусом,
    // держим его на месте при изменении размера окна.
    if (m_spinner) {
        m_spinner->move(width() - m_spinner->width() - 20, 20);
    }
}

void MainWindow::setupUi()
{
    setWindowTitle("Трекер задач: ЛР8 (Анимации)");
    resize(760, 700);
    setObjectName("MainWindow");

    // НОВОЕ (ЛР4): Корневой Layout с отступами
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
    m_model->setStringList({"Купить молоко", "Сделать ЛР5", "Позвонить маме"});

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

    // ============ ЛР8: ИНДИКАТОР «СОХРАНЕНИЯ» + УВЕДОМЛЕНИЯ ============
    m_spinner = new LoadingSpinner(this);
    m_spinner->move(width() - m_spinner->width() - 20, 20);
    m_spinner->hide();

    m_notification = new NotificationWidget(this);
    m_notification->hide();

    m_editDialog = new EditTaskDialog(this);

    // Комбобокс выбора кривой — реальная настройка «характера» анимаций списка.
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

    // НОВОЕ (ЛР8): кнопка «Сохранить» запускает эмуляцию сохранения со спиннером.
    connect(m_saveBtn.data(), &QPushButton::clicked, this, &MainWindow::onSave);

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
// ЛР6 + ЛР8: прогресс + пульсация кастомного свойства
// ============================================================
void MainWindow::updateProgress()
{
    if (!m_progressWidget) return;
    int total = m_model->rowCount();
    int completed = (total > 0) ? total - 1 : 0;
    m_progressWidget->setProgress(completed, total);
    // НОВОЕ (ЛР8): реальная обратная связь — кольцо пульсирует при изменениях.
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

    // НОВОЕ (ЛР8): ГРУППА АНИМАЦИЙ на реальном сценарии «добавили задачу».
    // sequential( parallel(scrollToNew + pulse), pause, scrollBack )
    auto *seq = new QSequentialAnimationGroup(this);

    // НОВОЕ (ЛР8): берём указатель на скроллбар ОДИН раз.
    // QScrollBar — QObject, но для вызова value()/maximum() нужен полный тип
    // (см. #include <QScrollBar> в шапке файла).
    QScrollBar *vsb = m_view->verticalScrollBar();

    // 1) Параллельно: прокрутка к новой строке + пульс прогресса.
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

    // 2) Пауза — пользователь видит новую задачу.
    auto *pause = new QPauseAnimation(400);

    // 3) Прокрутка обратно к началу.
    auto *scrollBack = new QPropertyAnimation(vsb, "value", this);
    scrollBack->setDuration(350);
    scrollBack->setStartValue(vsb->maximum());
    scrollBack->setEndValue(0);
    scrollBack->setEasingCurve(QEasingCurve::InOutQuad);

    seq->addAnimation(par);
    seq->addAnimation(pause);
    seq->addAnimation(scrollBack);
    seq->start(QAbstractAnimation::DeleteWhenStopped);

    // НОВОЕ (ЛР8): уведомление по реальному событию «задача добавлена».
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
        // НОВОЕ (ЛР8): уведомление по реальному событию «задача удалена».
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
        // НОВОЕ (ЛР8): уведомление по реальному событию.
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
    // НОВОЕ (ЛР8): реальная фича — индикатор фоновой операции.
    // Пока идёт эмуляция сохранения (800 мс), в правом верхнем углу
    // крутится спиннер. GUI при этом НЕ блокируется — поле ввода
    // и список продолжают работать (анимация идёт через цикл событий).
    if (m_spinner->spinning()) return;   // уже сохраняем — не дублируем

    m_spinner->show();
    m_spinner->fadeIn(200);
    m_spinner->startSpin();
    setStatus("Сохранение...");
    logUserAction("Сохранение запущено");

    // Эмуляция фоновой операции: через 800 мс «сохранение» завершится.
    QTimer::singleShot(800, this, &MainWindow::finishSaveAnimation);
}

void MainWindow::finishSaveAnimation()
{
    m_spinner->stopSpin();
    m_spinner->fadeOut(200);
    setStatus("Данные сохранены (Ctrl+S)");
    logUserAction("Сохранение завершено");
    // НОВОЕ (ЛР8): уведомление по завершении реального действия.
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

// ============================================================
// ЛР8: вспомогалка — выбранная кривая
// ============================================================
QEasingCurve MainWindow::selectedEasing() const
{
    return QEasingCurve(static_cast<QEasingCurve::Type>(
        m_easingCombo->currentData().toInt()));
}