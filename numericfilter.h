#ifndef NUMERICFILTER_H
#define NUMERICFILTER_H

#include <QObject>

// НОВОЕ (ЛР7): Фильтр для поля "Приоритет" (только цифры).
// Q_OBJECT появился вместе с собственным сигналом inputBlocked:
// само переопределение eventFilter() макроса не требует (ЛР4/ЛР5),
// а сигнал без MOC не работает (ЛР1/ЛР6).
class NumericFilter : public QObject
{
    Q_OBJECT
public:
    explicit NumericFilter(QObject *parent = nullptr);

    // ЗАЩИТА: Перехват событий ДО того, как они дойдут до наблюдаемого виджета.
    bool eventFilter(QObject *watched, QEvent *event) override;

signals:
    // Окно подписывается, чтобы показать причину блокировки в статусе/логе.
    void inputBlocked(const QString &reason);

private:
    static bool isDigitsOnly(const QString &s);
};

#endif // NUMERICFILTER_H