#pragma once

#include <QWidget>

class QToolButton;
class QLabel;

/**
 * Custom window title bar: draggable strip with the HPB wordmark on the left
 * and minimize / maximize-restore / close buttons on the right.
 *
 * The parent FramelessWindow asks isInteractiveAt() during WM_NCHITTEST so the
 * buttons stay clickable while the rest of the bar acts as the caption.
 */
class TitleBar : public QWidget {
    Q_OBJECT
public:
    explicit TitleBar(QWidget* parent = nullptr);

    /// True when the title-bar-local point is over a window control button.
    bool isInteractiveAt(const QPoint& localPoint) const;

    /// Update the maximize/restore glyph to match window state.
    void setMaximized(bool maximized);

private slots:
    void onMinimize();
    void onMaximizeRestore();
    void onClose();

private:
    QToolButton* m_btnMin   = nullptr;
    QToolButton* m_btnMax   = nullptr;
    QToolButton* m_btnClose = nullptr;
    QLabel*      m_wordmark = nullptr;
};
