#pragma once

#include <QWidget>

class QLabel;
class QGraphicsOpacityEffect;
class QPropertyAnimation;
class QTimer;

namespace hpb {

/// Transient notification banner (bottom-center of its parent) with fade in/out.
class Toast : public QWidget {
    Q_OBJECT
public:
    enum class Level { Info, Warning, Error };
    explicit Toast(QWidget* parent);

    void showMessage(const QString& text, Level level = Level::Info, int ms = 3200);
    void reposition();

private:
    QLabel*                 m_label = nullptr;
    QGraphicsOpacityEffect* m_opacity = nullptr;
    QPropertyAnimation*     m_anim = nullptr;
    QTimer*                 m_hideTimer = nullptr;
};

} // namespace hpb
