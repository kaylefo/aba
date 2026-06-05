#pragma once

#include "app/FramelessWindow.h"

class QStackedWidget;
class QWidget;
class QPropertyAnimation;
class SideBar;

namespace hpb { class AppController; class Toast; }

/**
 * Top-level application window: frameless chrome + a workspace layout —
 * a slim left icon rail, a persistent live-video hero in the center, and a
 * collapsible right drawer whose contents swap with the rail selection.
 */
class MainWindow : public FramelessWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

    /// Open a video file, switch to the LIVE hero and start playback.
    /// Used for "open with" / command-line launch.
    void playFile(const QString& path);

    /// Enable per-frame CSV telemetry (diagnostics).
    void enableMetrics(const QString& csvPath);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void onNavChanged(int railIndex);
    void setDrawerOpen(bool open);

    hpb::AppController* m_controller  = nullptr;
    SideBar*           m_rail         = nullptr;
    QStackedWidget*    m_centerStack  = nullptr;   // {Live hero, People gallery}
    QWidget*           m_drawer       = nullptr;   // collapsible right panel host
    QStackedWidget*    m_drawerStack  = nullptr;   // {Devices, Blur, Performance, About}
    QPropertyAnimation* m_drawerAnim  = nullptr;
    hpb::Toast*        m_toast        = nullptr;
};
