#pragma once

#include <QWidget>

class QVBoxLayout;
class TitleBar;

/**
 * A borderless top-level window that keeps native Windows behaviour
 * (resize, Aero snap, min/max animations, drop shadow) by stripping the
 * non-client frame in WM_NCCALCSIZE rather than using Qt::FramelessWindowHint.
 *
 * Layout: [ TitleBar ] on top, [ content widget ] filling the rest.
 */
class FramelessWindow : public QWidget {
    Q_OBJECT
public:
    explicit FramelessWindow(QWidget* parent = nullptr);

    /// Install the page body (sidebar + stacked pages live here).
    void setContentWidget(QWidget* content);

    TitleBar* titleBar() const { return m_titleBar; }

protected:
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    TitleBar*    m_titleBar = nullptr;
    QWidget*     m_content   = nullptr;
    QVBoxLayout* m_root      = nullptr;
    int          m_borderWidth = 6;   // logical px resize hit zone
    bool         m_shadowApplied = false;
};
