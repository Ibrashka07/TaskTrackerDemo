#ifndef PROGRESSWIDGET_H
#define PROGRESSWIDGET_H

#include <QWidget>

class QPropertyAnimation;

class ProgressWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal displayRatio READ displayRatio WRITE setDisplayRatio)
public:
    explicit ProgressWidget(QWidget *parent = nullptr);
    void setProgress(int completed, int total);
    qreal displayRatio() const { return m_ratio; }
    void setDisplayRatio(qreal ratio);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_completed = 0;
    int m_total = 0;
    qreal m_ratio = 0.0;
    QPropertyAnimation *m_animation;
};
#endif
