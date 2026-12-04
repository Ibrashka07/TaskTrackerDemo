#include "aboutdialog.h"

#include <QDebug>
#include <QEasingCurve>
#include <QLabel>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QVBoxLayout>

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("О программе — Трекер задач"));
    setMinimumWidth(320);

    auto *lay = new QVBoxLayout(this);
    auto *label = new QLabel(QStringLiteral(
                                 "Трекер задач (сквозной проект).\n"
                                 "ЛР8: анимации через QPropertyAnimation.\n"
                                 "Диалог появляется через windowOpacity."), this);
    label->setWordWrap(true);
    auto *ok = new QPushButton(QStringLiteral("Закрыть (fade out)"), this);

    lay->addWidget(label);
    lay->addWidget(ok);

    // ЗАЩИТА: лямбда-приёмник с контекстом this — собственный сигнал не нужен,
    // поэтому Q_OBJECT этому классу не требуется.
    connect(ok, &QPushButton::clicked, this, &AboutDialog::fadeOutAndClose);

    qDebug() << "[CREATE] AboutDialog";
}

void AboutDialog::showAnimated()
{
    // ЗАЩИТА (ЛР8): windowOpacity ставим ДО show(), иначе окно мигнёт непрозрачным.
    setWindowOpacity(0.0);
    show();

    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(400);
    a->setStartValue(0.0);
    a->setEndValue(1.0);
    a->setEasingCurve(QEasingCurve::InOutQuad);
    a->start(QAbstractAnimation::DeleteWhenStopped);

    qDebug() << "[DIALOG] fade in (windowOpacity 0->1)";
}

void AboutDialog::fadeOutAndClose()
{
    auto *a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(300);
    a->setStartValue(windowOpacity());
    a->setEndValue(0.0);
    a->setEasingCurve(QEasingCurve::OutQuad);

    // ЗАЩИТА: после fade out — скрыть и вернуть непрозрачность к 1.0,
    // чтобы следующее открытие снова начиналось с прозрачного состояния.
    connect(a, &QPropertyAnimation::finished, this, [this] {
        hide();
        setWindowOpacity(1.0);
    });

    a->start(QAbstractAnimation::DeleteWhenStopped);

    qDebug() << "[DIALOG] fade out (windowOpacity ->0)";
}