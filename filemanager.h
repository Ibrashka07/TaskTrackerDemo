#ifndef FILEMANAGER_H
#define FILEMANAGER_H

#include <QDialog>

class QFileSystemModel;
class QPlainTextEdit;
class QTreeView;

class FileManager : public QDialog
{
public:
    explicit FileManager(QWidget *parent = nullptr);
private:
    void setRoot(const QString &path);
    void showMetadata();
    void preview();
    void showMenu(const QPoint &pos);
    void copyFile(const QString &path);
    void renameEntry(const QString &path);
    void removeEntry(const QString &path);
    void warn(const QString &message);
    QFileSystemModel *m_model;
    QTreeView *m_tree;
    QPlainTextEdit *m_details;
};

#endif
