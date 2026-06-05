#pragma once

#include <QAbstractButton>

namespace hpb {

/**
 * A modern iOS/enterprise-style toggle switch (animated thumb). Behaves like a
 * checkable button — use isChecked()/setChecked()/toggled(bool). Painted entirely
 * in code so it is theme-consistent regardless of the platform style.
 */
class ToggleSwitch : public QAbstractButton {
    Q_OBJECT
    Q_PROPERTY(qreal pos READ pos WRITE setPos)
public:
    explicit ToggleSwitch(QWidget* parent = nullptr);

    QSize sizeHint() const override;
    qreal pos() const { return m_pos; }
    void  setPos(qreal p);

protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    void animateTo(bool on);

    qreal m_pos = 0.0;     // 0 = off (left), 1 = on (right)
    bool  m_hover = false;
};

} // namespace hpb
