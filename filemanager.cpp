#include "filemanager.h"
#include "taskstorage.h"
#include "taskdatabase.h"
#include <QInputDialog>
#include "inputvalidation.h"
#include <QDebug>
#include <QMenu>
#include <QStorageInfo>

#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStringConverter>
#include <QTreeView>
#include <QVBoxLayout>

FileManager::FileManager(QWidget *parent)
    : QDialog(parent), m_model(new QFileSystemModel(this)),
      m_tree(new QTreeView(this)), m_details(new QPlainTextEdit(this))
{
    setWindowTitle(tr("Файловый менеджер"));
    resize(850, 500);
    auto *layout = new QVBoxLayout(this);
    auto *toolbar = new QHBoxLayout;
    auto *root = new QPushButton(tr("Выбрать каталог…"), this);
    auto *view = new QPushButton(tr("Просмотр текста"), this);
    toolbar->addWidget(root);
    toolbar->addWidget(view);
    toolbar->addStretch();
    layout->addLayout(toolbar);

    auto *splitter = new QSplitter(this);
    splitter->addWidget(m_tree);
    splitter->addWidget(m_details);
    splitter->setSizes({400, 450});
    layout->addWidget(splitter);
    m_details->setReadOnly(true);
    m_model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
    // Изменения проходят через команды с проверками, не редактированием ячейки.
    m_model->setReadOnly(true);
    m_tree->setModel(m_model);
    m_tree->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_tree->setColumnWidth(0, 250);
    for (int i = 1; i < 4; ++i)
        m_tree->hideColumn(i);
    setRoot(QDir::homePath());
    connect(root, &QPushButton::clicked, this, [this] {
        const auto dir = QFileDialog::getExistingDirectory(this, tr("Корень дерева"),
                                                          m_model->rootPath());
        if (!dir.isEmpty())
            setRoot(dir);
    });
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_tree, &QTreeView::customContextMenuRequested, this, &FileManager::showMenu);
    connect(view, &QPushButton::clicked, this, &FileManager::preview);
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &FileManager::showMetadata);
    connect(m_tree, &QTreeView::doubleClicked, this, [this](const QModelIndex &index) {
        if (m_model->fileInfo(index).isFile())
            preview();
    });
}

void FileManager::setRoot(const QString &path)
{
    m_tree->selectionModel()->clear();
    m_tree->setRootIndex(m_model->setRootPath(path));
    showMetadata();
}

void FileManager::showMetadata()
{
    const auto index = m_tree->currentIndex();
    const auto path = index.isValid() ? m_model->filePath(index) : m_model->rootPath();
    const QFileInfo info(path);
    if (!info.exists()) {
        m_details->setPlainText(tr("Объект не найден: %1").arg(path));
        return;
    }
    const auto flag = [this](bool on) { return on ? tr("да") : tr("нет"); };
    m_details->setPlainText(
        tr("Имя: %1\nПуть: %2\nТип: %3\nРазмер: %4\nИзменён: %5\n"
           "Права: чтение — %6, запись — %7, выполнение — %8")
            .arg(info.fileName(), QDir::toNativeSeparators(path),
                 info.isDir() ? tr("каталог") : tr("файл"),
                 info.isFile() ? QLocale().formattedDataSize(info.size()) : tr("не применимо"),
                 QLocale().toString(info.lastModified(), QLocale::ShortFormat),
                 flag(info.isReadable()), flag(info.isWritable()), flag(info.isExecutable())));
}

void FileManager::preview()
{
    const auto index = m_tree->currentIndex();
    const QFileInfo info(m_model->filePath(index));
    if (!index.isValid() || !info.isFile() || !info.isReadable()) {
        warn(tr("Выберите существующий файл, доступный для чтения."));
        return;
    }
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        warn(file.errorString());
        return;
    }
    constexpr qint64 limit = 64 * 1024;
    const auto bytes = file.read(limit + 1);
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(bytes);
    if (file.error() != QFileDevice::NoError || bytes.contains('\0') || decoder.hasError()) {
        warn(tr("Не удалось прочитать файл как текст UTF-8."));
        return;
    }
    m_details->setPlainText(tr("Просмотр: %1\n\n%2%3").arg(info.fileName(), text,
        bytes.size() > limit ? tr("\n\n[Показано только начало файла]") : QString()));
}

void FileManager::warn(const QString &message)
{
    qWarning().noquote() << "[FILES]" << message;
    QMessageBox::warning(this, tr("Ошибка файловой операции"), message);
}

namespace {
bool activeDatabaseFile(const QString &path)
{
    const QFileInfo database(TaskDatabase::path());
    const QFileInfo source(path);
    if (source.absolutePath() != database.absolutePath())
        return false;
    const auto name = source.fileName();
    const auto base = database.fileName();
    return name == base || name == base + "-journal" || name == base + "-wal" || name == base + "-shm";
}

bool protectedEntry(const QString &path)
{
    const QFileInfo source(path), data(TaskStorage::path());
    const QString canonical = source.canonicalFilePath();
    const QString dataDir = QDir(data.absolutePath()).canonicalPath();
    if (canonical.isEmpty() || dataDir.isEmpty())
        return false;
    const QString relative = QDir(canonical).relativeFilePath(dataDir);
    return activeDatabaseFile(canonical) || canonical == QDir(dataDir).filePath(data.fileName()) ||
           relative == "." || (source.isDir() && !QDir::isAbsolutePath(relative)
                && relative != ".." && !relative.startsWith("../"));
}
}

void FileManager::showMenu(const QPoint &pos)
{
    const QModelIndex index = m_tree->indexAt(pos);
    if (!index.isValid())
        return;
    const auto path = m_model->filePath(index);
    const QFileInfo info(path);
    m_tree->setCurrentIndex(index);
    QMenu menu(this);
    auto *copy = menu.addAction(tr("Копировать…"));
    auto *rename = menu.addAction(tr("Переименовать…"));
    auto *remove = menu.addAction(tr("Удалить"));
    menu.addSeparator();
    auto *properties = menu.addAction(tr("Свойства"));
    copy->setEnabled(info.isFile() && !info.isSymLink() && !activeDatabaseFile(info.canonicalFilePath()));
    rename->setEnabled(!protectedEntry(path) && !info.isSymLink());
    remove->setEnabled(rename->isEnabled());
    auto *chosen = menu.exec(m_tree->viewport()->mapToGlobal(pos));
    if (chosen == copy)
        copyFile(path);
    else if (chosen == rename)
        renameEntry(path);
    else if (chosen == remove)
        removeEntry(path);
    else if (chosen == properties)
        showMetadata();
}

void FileManager::copyFile(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable() || info.isSymLink() || activeDatabaseFile(info.canonicalFilePath())) {
        warn(tr("Файл не найден или недоступен для копирования."));
        return;
    }
    const auto target = QFileDialog::getSaveFileName(this, tr("Куда скопировать"), path,
                                                    {}, nullptr, QFileDialog::DontConfirmOverwrite);
    if (target.isEmpty())
        return;
    const QFileInfo dest(target), dir(dest.absolutePath());
    if (dest.exists() || dest.isSymLink()) {
        warn(tr("Файл назначения уже существует. Выберите другое имя; перезапись отключена."));
        return;
    }
    if (!dir.isDir() || !dir.isWritable()) {
        warn(tr("Каталог назначения не существует или недоступен для записи."));
        return;
    }
    const QStorageInfo disk(dir.absoluteFilePath());
    if (disk.isValid() && disk.isReady() && disk.bytesAvailable() >= 0
        && disk.bytesAvailable() < info.size()) {
        warn(tr("Недостаточно места на диске назначения."));
        return;
    }
    QFile file(path);
    if (!file.copy(target))
        warn(tr("Копирование не удалось: %1").arg(file.errorString()));
    else
        qDebug() << "[FILES] Файл скопирован";
}

void FileManager::renameEntry(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || info.isSymLink() || protectedEntry(path)
        || !QFileInfo(info.absolutePath()).isWritable()) {
        warn(tr("Объект не найден, защищён или нет прав на изменение каталога."));
        return;
    }
    QInputDialog rename(this);
    rename.setWindowTitle(tr("Переименование"));
    rename.setLabelText(tr("Новое имя:"));
    rename.setInputMode(QInputDialog::TextInput);
    rename.setTextValue(info.fileName());
    if (auto *edit = rename.findChild<QLineEdit *>())
        InputValidation::line(edit, 255);
    if (rename.exec() != QDialog::Accepted)
        return;
    const auto name = rename.textValue().trimmed();
    if (name == info.fileName())
        return;
    if (name.isEmpty() || name == "." || name == ".." ||
        name.contains('/') || name.contains('\\') || name.contains(':')) {
        warn(tr("Укажите простое имя без разделителей пути."));
        return;
    }
    QDir dir(info.absolutePath());
    const QFileInfo target(dir.filePath(name));
    if (target.exists() || target.isSymLink()) {
        warn(tr("Это имя уже занято."));
        return;
    }
    if (!dir.rename(info.fileName(), name))
        warn(tr("Переименование не удалось. Проверьте права и имя."));
    else
        qDebug() << "[FILES] Объект переименован";
}

void FileManager::removeEntry(const QString &path)
{
    const QFileInfo info(path);
    if (!info.exists() || info.isSymLink() || protectedEntry(path)
        || !QFileInfo(info.absolutePath()).isWritable()) {
        warn(tr("Объект не найден, защищён или нет прав на изменение каталога."));
        return;
    }
    if (QMessageBox::question(this, tr("Удаление"),
        tr("Удалить безвозвратно %1?\n%2").arg(info.isDir() ? tr("пустой каталог") : tr("файл"), path),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (info.isDir()) {
        if (!QDir(info.absolutePath()).rmdir(info.fileName()))
            warn(tr("Не удалось удалить каталог. Удалять можно только пустые каталоги."));
        else
            qDebug() << "[FILES] Каталог удалён";
    } else {
        QFile file(path);
        if (!file.remove())
            warn(tr("Не удалось удалить файл: %1").arg(file.errorString()));
        else
            qDebug() << "[FILES] Файл удалён";
    }
    showMetadata();
}
