#pragma once

#include "pages/Page.h"
#include "app/AppController.h"

class QLabel;
class QTimer;
class QButtonGroup;

class PerformancePage : public Page {
    Q_OBJECT
public:
    explicit PerformancePage(hpb::AppController* controller, QWidget* parent = nullptr);

private slots:
    void refreshMetrics();

private:
    hpb::AppController* m_controller = nullptr;
    QTimer*            m_timer = nullptr;
    QButtonGroup*      m_backendGroup = nullptr;

    QLabel* m_backendVal   = nullptr;
    QLabel* m_captureFps   = nullptr;
    QLabel* m_inferFps     = nullptr;
    QLabel* m_inferMs      = nullptr;
    QLabel* m_renderMs     = nullptr;
    QLabel* m_latencyMs    = nullptr;
    QLabel* m_capQueue     = nullptr;
    QLabel* m_renderQueue  = nullptr;

    bool m_loading = false;
};
