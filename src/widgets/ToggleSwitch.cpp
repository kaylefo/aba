#include "widgets/ToggleSwitch.h"

#include <QPainter>
#include <QPropertyAnimation>

namespace hpb {

ToggleSwitch::ToggleSwitch(QWidget* parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    connect(this, &QAbstractButton::toggled, this, [this](bool on) { animateTo(on); });
}

QSize ToggleSwitch::sizeHint() const
{
    return QSize(46, 26);
}

void ToggleSwitch::setPos(qreal p)
{
    m_pos = p;
    update();
}

void ToggleSwitch::animateTo(bool on)
{
    auto* anim = new QPropertyAnimation(this, "pos", this);
    anim->setDuration(150);
    anim->setStartValue(m_pos);
    anim->setEndValue(on ? 1.0 : 0.0);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void ToggleSwitch::enterEvent(QEnterEvent*)
{
    m_hover = true;
    update();
}

void ToggleSwitch::leaveEvent(QEvent*)
{
    m_hover = false;
    update();
}

void ToggleSwitch::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRectF r = rect().adjusted(1, 1, -1, -1);
    const qreal radius = r.height() / 2.0;

    // Track: slate when off, cyan accent when on (interpolated by m_pos).
    const QColor off(0x2A, 0x33, 0x3F);
    const QColor on(0x3D, 0xA9, 0xFC);
    QColor track(
        int(off.red()   + (on.red()   - off.red())   * m_pos),
        int(off.green() + (on.green() - off.green()) * m_pos),
        int(off.blue()  + (on.blue()  - off.blue())  * m_pos));
    if (m_hover) track = track.lighter(112);
    p.setPen(Qt::NoPen);
    p.setBrush(track);
    p.drawRoundedRect(r, radius, radius);

    // Thumb.
    const qreal d = r.height() - 6.0;
    const qreal x = r.left() + 3.0 + (r.width() - d - 6.0) * m_pos;
    p.setBrush(QColor(0xF2, 0xF5, 0xFA));
    p.drawEllipse(QRectF(x, r.top() + 3.0, d, d));
}

} // namespace hpb
