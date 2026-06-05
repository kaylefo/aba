#include "widgets/Toast.h"

#include <QLabel>
#include <QHBoxLayout>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QTimer>
#include <QStyle>

namespace hpb {

Toast::Toast(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("Toast");
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setVisible(false);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(18, 12, 18, 12);
    m_label = new QLabel(this);
    m_label->setObjectName("ToastText");
    layout->addWidget(m_label);

    m_opacity = new QGraphicsOpacityEffect(this);
    m_opacity->setOpacity(0.0);
    setGraphicsEffect(m_opacity);

    m_anim = new QPropertyAnimation(m_opacity, "opacity", this);
    m_anim->setDuration(180);

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    connect(m_hideTimer, &QTimer::timeout, this, [this] {
        m_anim->stop();
        m_anim->setStartValue(m_opacity->opacity());
        m_anim->setEndValue(0.0);
        m_anim->start();
        connect(m_anim, &QPropertyAnimation::finished, this, [this] {
            if (m_opacity->opacity() < 0.01) setVisible(false);
        });
    });
}

void Toast::showMessage(const QString& text, Level level, int ms)
{
    m_label->setText(text);
    const char* state = level == Level::Error ? "error"
                      : level == Level::Warning ? "warn" : "info";
    setProperty("level", state);
    style()->unpolish(this);
    style()->polish(this);

    setVisible(true);
    adjustSize();
    reposition();
    raise();

    m_anim->stop();
    m_anim->setStartValue(m_opacity->opacity());
    m_anim->setEndValue(1.0);
    m_anim->start();
    m_hideTimer->start(ms);
}

void Toast::reposition()
{
    if (!parentWidget())
        return;
    adjustSize();
    const int x = (parentWidget()->width() - width()) / 2;
    const int y = parentWidget()->height() - height() - 28;
    move(qMax(0, x), qMax(0, y));
}

} // namespace hpb
