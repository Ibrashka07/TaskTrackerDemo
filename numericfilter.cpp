#include "numericfilter.h"
#include <QEvent>
#include <QKeyEvent>
#include <QDebug>

NumericFilter::NumericFilter(QObject *parent) : QObject(parent) {
    qDebug() << "[CREATE] NumericFilter";
}

bool NumericFilter::isDigitsOnly(const QString &s) {
    if (s.isEmpty()) return false;
    for (const QChar &c : s) if (!c.isDigit()) return false;
    return true;
}

bool NumericFilter::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        // ЗАЩИТА (ЛР7): QEvent не QObject, приводим через static_cast после проверки типа.
        auto *ke = static_cast<QKeyEvent*>(event);
        const int key = ke->key();

        // 1. Служебные клавиши пропускаем ПО КОДУ, не глядя на text():
        // иначе Backspace/стрелки (text() пуст) были бы заблокированы.
        switch (key) {
        case Qt::Key_Backspace: case Qt::Key_Delete:
        case Qt::Key_Left: case Qt::Key_Right:
        case Qt::Key_Tab: case Qt::Key_Return: case Qt::Key_Enter:
            return false; // пропустить
        }

        // 2. Ctrl-комбинации: не ломаем копирование/выделение/отмену.
        if (ke->modifiers() & (Qt::ControlModifier | Qt::MetaModifier | Qt::AltModifier))
            return false;
        if (ke->text().isEmpty()) return false;

        // 3. Символы: только цифры.
        if (!isDigitsOnly(ke->text())) {
            emit inputBlocked("Приоритет: только цифры!");
            return true; // съесть: символ в поле не попадёт
        }
    }
    // Всё прочее (Paint, Focus, KeyRelease...) - пропускаем без изменений.
    return QObject::eventFilter(watched, event);
}