#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <thread>

#include "core/FramePacket.h"
#include "core/BoundedQueue.h"
#include "core/FaceTracker.h"

#include <QHash>

namespace hpb {

class FrameSource;
class FaceDetector;
class FaceRecognizer;

/**
 * Three-stage pipeline:
 *   capture thread  --[capQ, drop-oldest]-->  inference thread  --[renderQ]-->  GUI render
 *
 * The capture thread only reads frames. The inference thread runs YuNet +
 * FaceTracker (Kalman smoothing / bridging). Both queues drop the oldest frame
 * under load so latency never grows a backlog. The render stage is the GUI
 * thread (required for the QOpenGLWidget context); it drains the newest packet
 * on framePending().
 */
class Pipeline : public QObject {
    Q_OBJECT
public:
    Pipeline(FaceDetector* detector, FaceRecognizer* recognizer, QObject* parent = nullptr);
    ~Pipeline() override;

    void start(FrameSource* source);
    void stop();
    bool isRunning() const { return m_running; }
    void setCaptureEnabled(bool on) { m_captureEnabled.store(on); }

    /// Take the most recent processed packet (drops any older ones).
    bool takeLatest(FramePacket& out) { return m_renderQ.tryPopLatest(out); }

    // Live metrics (for the Performance page, slice 7).
    int    captureQueueDepth() { return static_cast<int>(m_capQ.size()); }
    int    renderQueueDepth()  { return static_cast<int>(m_renderQ.size()); }
    double lastInferenceMs() const { return m_lastInferenceMs.load(); }

signals:
    void framePending();
    void captureFpsChanged(double fps);
    void inferenceFpsChanged(double fps);
    void error(const QString& message);
    /// A throttled face observation for the identity bank (queued to GUI thread).
    void faceSighting(int trackId, const cv::Mat& embedding, const cv::Mat& crop,
                      qint64 nowMs, float quality);

private:
    void captureLoop();
    void inferenceLoop();

    FaceDetector*   m_detector;
    FaceRecognizer* m_recognizer;
    FrameSource*    m_source = nullptr;

    BoundedQueue<FramePacket> m_capQ{2};
    BoundedQueue<FramePacket> m_renderQ{1};
    FaceTracker               m_tracker;

    std::thread      m_capThread;
    std::thread      m_infThread;
    std::atomic_bool m_stop{false};
    std::atomic_bool m_captureEnabled{false};
    std::atomic<double> m_lastInferenceMs{-1.0};
    bool             m_running = false;
    QHash<int, qint64> m_lastEmbedMs;     // inference-thread only
};

} // namespace hpb
