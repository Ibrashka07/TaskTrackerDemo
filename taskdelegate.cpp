#include "taskdelegate.h"
#include "inputvalidation.h"
#include <QDebug>
#include <QLineEdit>
#include <QPainter>
#include <QPen>
#include <QColor>
#include <QPalette>
#include <QStyle>

TaskDelegate::TaskDelegate(QObject *parent) : QStyledItemDelegate(parent) {}

QWidget *TaskDelegate::createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const
{
    // ЗАЩИТА: View сам удалит редактор, когда редактирование закончится.
    qDebug() << "[EDITOR] Открыт QLineEdit для редактирования задачи";
    auto *editor = new QLineEdit(parent);
    InputValidation::line(editor, 1000);
    return editor;
}

void TaskDelegate::setEditorData(QWidget *editor, const QModelIndex &index) const
{
    // ЗАЩИТА: Копируем текущий текст из модели в редактор.
    const QString value = index.data(Qt::EditRole).toString();
    if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        le->setText(value);
    }
}

void TaskDelegate::setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const
{
    Q_ASSERT(model && index.isValid() && index.model() == model);
    if (!model || !index.isValid() || index.model() != model) {
        qCritical() << "[EDITOR] Недействительный индекс или модель";
        return;
    }
    // ЗАЩИТА: Сохраняем текст обратно в МОДЕЛЬ.
    if (auto *le = qobject_cast<QLineEdit*>(editor)) {
        if (!InputValidation::required(le)) {
            qWarning() << "[VALIDATION] Пустое или недопустимое название в таблице";
            return;
        }
        if (model->setData(index, le->text().trimmed(), Qt::EditRole))
            qDebug() << "[EDITOR] Название изменено в модели";
        else
            qWarning() << "[EDITOR] Модель не приняла название";
    }
}

void TaskDelegate::updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option, const QModelIndex &) const
{
    // ЗАЩИТА: Редактор ложится ровно на ячейку.
    editor->setGeometry(option.rect);
}

void TaskDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const int gutter = 20; // Полоса слева под галочку

    // 1. Рисуем выделение
    if (option.state & QStyle::State_Selected) {
        painter->save();
        painter->fillRect(option.rect, option.palette.brush(QPalette::Highlight));
        painter->restore();
    }

    // 2. Рисуем базовый текст (сдвигаем вправо)
    QStyleOptionViewItem opt = option;
    opt.rect.adjust(gutter, 0, 0, 0);
    QStyledItemDelegate::paint(painter, opt, index);

    // 3. Рисуем маркер (ЛР5)
    // ЗАЩИТА: save()/restore() обязательны, чтобы не сломать отрисовку соседних ячеек!
    painter->save();
    const QRect r = option.rect;

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(option.state & QStyle::State_Selected ? Qt::white : QColor("#3498db"));
    painter->setPen(Qt::NoPen);

    // Рисуем кружок слева от задачи
    painter->drawEllipse(r.left() + 6, r.center().y() - 3, 6, 6);

    painter->restore();
}