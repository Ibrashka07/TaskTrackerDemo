#ifndef TASKDELEGATE_H
#define TASKDELEGATE_H

#include <QStyledItemDelegate>

// НОВОЕ (ЛР5): Кастомный делегат для списка задач.
// Q_OBJECT НЕ нужен: класс только переопределяет виртуальные методы
// (paint, createEditor и т.д.) и не имеет своих сигналов/слотов.
class TaskDelegate : public QStyledItemDelegate
{
public:
    explicit TaskDelegate(QObject *parent = nullptr);

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void setEditorData(QWidget *editor, const QModelIndex &index) const override;
    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override;
    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
};

#endif // TASKDELEGATE_H