#pragma once

#include "pages/Page.h"
#include "app/AppController.h"
#include "core/CameraEnumerator.h"

#include <QVector>

class QComboBox;
class QPushButton;
class QLabel;

class DevicesPage : public Page {
    Q_OBJECT
public:
    explicit DevicesPage(hpb::AppController* controller, QWidget* parent = nullptr);

private slots:
    void onRefresh();
    void onDeviceChanged(int index);
    void onResolutionChanged(int index);
    void onFpsChanged(int index);
    void onOpenFile();
    void onStop();
    void onCamerasChanged();
    void onStatusChanged(hpb::AppController::Status status, const QString& message);

private:
    void rebuildFormatCombos();
    void populateFps(int resolutionIndex);
    void applySelection();
    void setControlsEnabled(bool haveDevice);

    hpb::AppController* m_controller = nullptr;

    QComboBox*   m_deviceCombo = nullptr;
    QComboBox*   m_resCombo    = nullptr;
    QComboBox*   m_fpsCombo    = nullptr;
    QPushButton* m_refreshBtn  = nullptr;
    QPushButton* m_fileBtn     = nullptr;
    QPushButton* m_stopBtn     = nullptr;
    QLabel*      m_statusDot   = nullptr;
    QLabel*      m_statusText  = nullptr;
    QLabel*      m_noCamHint   = nullptr;

    QVector<hpb::CameraFormat> m_formats;
    bool m_loading = false;
    bool m_restored = false;
};
