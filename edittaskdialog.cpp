#include "edittaskdialog.h"
#include "inputvalidation.h"

#include <QDebug>
#include <QEasingCurve>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVBoxLayout>

EditTaskDialog::EditTaskDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Редактирование задачи"));
    setMinimumWidth(320);

    auto *lay = new QVBoxLayout(this);
    lay->addWidget(new QLabel(QStringLiteral("Название задачи:"), this));

    m_edit = new QLineEdit(this);
    InputValidation::line(m_edit, 1000);
    lay->addWidget(m_edit);

    auto *btnRow = new QHBoxLayout();
    m_okBtn     = new QPushButton(QStringLiteral("Сохранить"), this);
    m_cancelBtn = new QPushButton(QStringLiteral("Отмена"), this);
    btnRow->addStretch();
    btnRow->addWidget(m_cancelBtn);
    btnRow->addWidget(m_okBtn);
    lay->addLayout(btnRow);

    connect(m_edit, &QLineEdit::textChanged, this, [this] {
        m_okBtn->setEnabled(InputValidation::required(m_edit));
    });
    // ЗАЩИТА: лямбды с контекстом this — собственные сигналы не нужны.
    connect(m_okBtn, &QPushButton::clicked, this, [this] {
        fadeOutAndClose();   // плавно закрываем и подтверждаем
    });
    connect(m_cancelBtn, &QPushButton::clicked, this, [this] {
        // Отмена: сбрасываем результат и плавно закрываем
        reject();
        // Плавное исчезновение для отмены тоже приятно — но здесь
        // достаточно простого reject(); fadeOutAndClose используем для accept.
    });

    qDebug() << "[CREATE] EditTaskDialog";
}

bool EditTaskDialog::editTask(const QString &currentText, QString &outText)
{
    m_edit->setText(currentText);
    m_okBtn->setEnabled(InputValidation::required(m_edit));
    m_edit->selectAll();
    showAnimated();

    // exec() блокирует до закрытия диалога — это нормально для модального
    // диалога (анимация внутри всё равно идёт через цикл событий).
    const int rc = exec();
    if (rc == QDialog::Accepted) {
        outText = m_edit->text().trimmed();
        return !outText.isEmpty();
    }
    return false;
}

void EditTaskDialog::showAnimated()
{
    // ЗАЩИТА (ЛР8): windowOpacity ставим ДО show(), иначе окно мигнёт.
    setWindowOpacity(0.0);
    show();

    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(350);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::InOutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

void EditTaskDialog::fadeOutAndClose()
{
    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(250);
    a->setStartValue(windowOpacity());
    a->setEndValue(0.0);
    a->setEasingCurve(QEasingCurve::OutQuad);

    connect(a, &QPropertyAnimation::finished, this, [this] {
        accept();                // подтверждаем изменения
        setWindowOpacity(1.0);   // вернуть для следующего показа
    });

    a->start(QAbstractAnimation::DeleteWhenStopped);
}