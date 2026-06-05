#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <QHash>
#include <memory>

#include "core/CameraEnumerator.h"
#include "core/FramePacket.h"
#include "core/BlurParams.h"
#include "core/InferenceBackend.h"
#include <string>

class QFile;   // global scope (not hpb::QFile)

namespace hpb {

class FrameSource;
class Pipeline;
class FaceDetector;
class FaceRecognizer;
class UserBank;

/**
 * Shared application state. Owns the active FrameSource, drives camera
 * enumeration, and reports a live connection status. Pages observe it; the
 * LIVE page (slice 3) will pull frames from source().
 */
class AppController : public QObject {
    Q_OBJECT
public:
    enum class Status { Idle, Connecting, Connected, NoSignal, Error };
    Q_ENUM(Status)

    explicit AppController(QObject* parent = nullptr);
    ~AppController() override;

    const QVector<CameraDevice>& cameras() const { return m_cameras; }
    Status   status() const { return m_status; }
    QString  statusMessage() const { return m_statusMessage; }
    FrameSource* source() const { return m_source.get(); }
    bool     hasSource() const { return m_source != nullptr; }
    bool     isRunning() const { return m_running; }
    bool     detectorAvailable() const { return m_detectorOk; }
    const BlurParams& blurParams() const { return m_blurParams; }
    InferenceBackend  backend() const { return m_backend; }
    QString  activeBackendName() const;

    UserBank* userBank() const { return m_userBank; }
    bool      captureEnabled() const { return m_captureEnabled; }
    bool      recognizerAvailable() const { return m_recognizerOk; }
    QString   nameForTrack(int trackId) const;

public slots:
    void refreshCameras();
    void openCamera(int deviceIndex, int width, int height, double fps);
    void openVideoFile(const QString& path);
    void stop();

    /// Capture lifecycle (driven by the LIVE page Start/Stop).
    void startCapture();
    void stopCapture();

    /// Blur configuration (mutated by the LIVE knob and the Blur Settings page).
    void setBlurParams(const BlurParams& params);
    void setBlurStrength(double strength01);
    void setBlurEnabled(bool enabled);
    void setBlurStyle(BlurStyle style);
    void setMaskShape(MaskShape shape);
    void setFeather(double feather01);
    void setRoiPadding(double padding01);
    void setBlurAllFaces(bool all);

    /// Switch the detection backend (Auto/DirectML/CPU); rebuilds the detector.
    void setBackend(InferenceBackend backend);

    /// Enable/disable face capture & identification (opt-in; persisted).
    void setCaptureEnabled(bool on);

signals:
    void camerasChanged();
    void statusChanged(hpb::AppController::Status status, const QString& message);
    void sourceChanged(hpb::FrameSource* source);

    void runningChanged(bool running);
    void frameReady(const hpb::FramePacket& packet);
    void captureFpsChanged(double fps);
    void inferenceFpsChanged(double fps);
    void blurParamsChanged(const hpb::BlurParams& params);
    void backendChanged(const QString& activeName);
    void captureEnabledChanged(bool on);
    void userIdentified(int trackId, int userId, const QString& name);

private slots:
    void onFaceSighting(int trackId, const cv::Mat& embedding, const cv::Mat& crop,
                        qint64 nowMs, float quality);

public:
    /// Live pipeline metrics for the Performance page (slice 7).
    int    captureQueueDepth() const;
    int    renderQueueDepth() const;
    double lastInferenceMs() const;
    double captureFps() const { return m_captureFps; }
    double inferenceFps() const { return m_inferenceFps; }
    double lastRenderMs() const { return m_lastRenderMs; }
    double lastEndToEndMs() const { return m_lastE2EMs; }

    /// Reported by the LIVE view each painted frame.
    void reportRenderMetrics(double endToEndMs, double renderMs);

    /// Enable per-frame CSV telemetry (diagnostics; off unless a path is given).
    void enableMetricsLog(const QString& csvPath);

private slots:
    void onCaptureError(const QString& message);
    void onFramePending();
    void onCaptureFps(double fps);
    void onInferenceFps(double fps);

private:
    void setStatus(Status status, const QString& message);
    void loadSettings();
    void saveSettings() const;

    QVector<CameraDevice>          m_cameras;
    std::unique_ptr<FrameSource>   m_source;
    std::unique_ptr<Pipeline>       m_pipeline;
    std::unique_ptr<FaceDetector>   m_detector;
    std::unique_ptr<FaceRecognizer> m_recognizer;
    UserBank*                       m_userBank = nullptr;   // QObject child
    bool                            m_detectorOk = false;
    bool                            m_recognizerOk = false;
    bool                            m_captureEnabled = false;
    QHash<int, int>                 m_trackUser;            // trackId -> userId
    bool                           m_running = false;
    BlurParams                     m_blurParams;
    InferenceBackend               m_backend = InferenceBackend::Auto;
    std::string                    m_modelPath;
    double                         m_captureFps = 0.0;
    double                         m_inferenceFps = 0.0;
    double                         m_lastRenderMs = 0.0;
    double                         m_lastE2EMs = 0.0;
    std::unique_ptr<QFile>         m_metricsFile;
    int                            m_lastFaces = 0;
    Status                         m_status = Status::Idle;
    QString                        m_statusMessage = QStringLiteral("Idle");
};

} // namespace hpb
