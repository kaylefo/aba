#pragma once

#include "pages/Page.h"
#include "app/AppController.h"
#include "core/FramePacket.h"

class QPushButton;
class QLabel;
class QWidget;

namespace hpb { class VideoView; class DetectionOverlay; }

class LivePage : public Page {
    Q_OBJECT
public:
    explicit LivePage(hpb::AppController* controller, QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onStartStop();
    void onRunningChanged(bool running);
    void onFrame(const hpb::FramePacket& packet);
    void onCaptureFps(double fps);
    void onRendered(double endToEndMs, double renderMs);
    void onSourceChanged(hpb::FrameSource* source);
    void onHudToggled(bool on);
    void onBoxesToggled(bool on);
    void onBlurParamsChanged(const hpb::BlurParams& params);

private:
    void layoutOverlays();
    void updateEmptyState();

    hpb::AppController*     m_controller = nullptr;
    hpb::VideoView*         m_view       = nullptr;
    hpb::DetectionOverlay*  m_overlay    = nullptr;

    // HUD overlay (child of m_view)
    QWidget* m_hud      = nullptr;
    QLabel*  m_hudFps   = nullptr;
    QLabel*  m_hudInfer = nullptr;
    QLabel*  m_hudLat   = nullptr;
    QLabel*  m_hudFaces = nullptr;

    // Empty-state overlay (child of m_view)
    QWidget* m_empty       = nullptr;
    QLabel*  m_emptyLabel  = nullptr;

    QLabel*  m_idIndicator = nullptr;   // "● Identifying" when capture is on

    QPushButton* m_startBtn    = nullptr;
    QPushButton* m_hudToggle   = nullptr;
    QPushButton* m_boxesToggle = nullptr;
    QLabel*      m_detWarning  = nullptr;
    class QSlider* m_blurSlider = nullptr;
    QLabel*      m_blurValue   = nullptr;

    bool m_running = false;
};
