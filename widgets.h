#ifndef WIDGETS_H
#define WIDGETS_H

#include <QDebug>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

// 1. Метка (для заголовков и статуса)
class LogLabel : public QLabel {
public:
    explicit LogLabel(const QString &text, QWidget *parent = nullptr)
        : QLabel(text, parent)
    {
        qDebug() << "[CREATE] LogLabel" << text;
    }
    ~LogLabel() override {
        qDebug() << "[DESTROY] LogLabel" << text();
    }
};

// 2. Поле ввода
class LogLineEdit : public QLineEdit {
public:
    explicit LogLineEdit(QWidget *parent = nullptr) : QLineEdit(parent) {
        qDebug() << "[CREATE] LogLineEdit";
    }
    ~LogLineEdit() override {
        qDebug() << "[DESTROY] LogLineEdit";
    }
};

// 3. Кнопка
class LogButton : public QPushButton {
public:
    explicit LogButton(const QString &text, QWidget *parent = nullptr)
        : QPushButton(text, parent)
    {
        qDebug() << "[CREATE] LogButton" << text;
    }
    ~LogButton() override {
        qDebug() << "[DESTROY] LogButton" << text();
    }
};

#endif // WIDGETS_H