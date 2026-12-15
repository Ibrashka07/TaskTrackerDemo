#include "filemanager.h"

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
    QMessageBox::warning(this, tr("Ошибка файловой операции"), message);
}
