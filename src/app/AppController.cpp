#include "app/AppController.h"
#include "app/Pipeline.h"

#include "core/CameraFrameSource.h"
#include "core/VideoFileFrameSource.h"
#include "core/FaceDetector.h"
#include "core/FaceRecognizer.h"
#include "core/UserBank.h"

#include <opencv2/core.hpp>
#include <opencv2/core/ocl.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QTimer>
#include <QDateTime>
#include <QFile>
#include <algorithm>

namespace hpb {

AppController::AppController(QObject* parent)
    : QObject(parent)
{
    qRegisterMetaType<cv::Mat>("cv::Mat");
    qRegisterMetaType<hpb::FramePacket>("hpb::FramePacket");

    loadSettings();   // restore backend + blur params before building the detector

    // Persist whenever blur or backend change.
    connect(this, &AppController::blurParamsChanged, this, [this] { saveSettings(); });
    connect(this, &AppController::backendChanged,    this, [this] { saveSettings(); });

    // Load YuNet. Look next to the exe (deployed) then the source tree.
    m_detector = std::make_unique<FaceDetector>();
    const QString modelName = QStringLiteral("face_detection_yunet_2023mar.onnx");
    const QStringList candidates = {
        QCoreApplication::applicationDirPath() + "/models/" + modelName,
        QCoreApplication::applicationDirPath() + "/" + modelName,
    };
    for (const QString& path : candidates) {
        if (QFileInfo::exists(path)) {
            m_modelPath = path.toStdString();
            if (m_detector->load(m_modelPath, m_backend)) {
                m_detectorOk = true;
                break;
            }
        }
    }

    // Load SFace recognizer (GPU via OpenCL when available).
    m_recognizer = std::make_unique<FaceRecognizer>();
    {
        const QString recName = QStringLiteral("face_recognition_sface_2021dec.onnx");
        const QStringList recCandidates = {
            QCoreApplication::applicationDirPath() + "/models/" + recName,
            QCoreApplication::applicationDirPath() + "/" + recName,
        };
        // SFace runs on CPU: the model is tiny and embedded once-per-track, and the
        // OpenCV-DNN OpenCL path fails to build kernels on some GPUs (NVIDIA) and
        // thrashes. CPU is fast (~2-4 ms) and rock-solid.
        const bool useOpenCL = false;
        for (const QString& path : recCandidates) {
            if (QFileInfo::exists(path) && m_recognizer->load(path.toStdString(), useOpenCL)) {
                m_recognizerOk = true;
                break;
            }
        }
    }

    // Identity bank + 30-day photo expiry sweep.
    m_userBank = new UserBank(this);
    m_userBank->sweepExpired(QDateTime::currentMSecsSinceEpoch());
    auto* sweepTimer = new QTimer(this);
    sweepTimer->setInterval(60 * 60 * 1000);   // hourly
    connect(sweepTimer, &QTimer::timeout, this, [this] {
        m_userBank->sweepExpired(QDateTime::currentMSecsSinceEpoch());
    });
    sweepTimer->start();

    m_pipeline = std::make_unique<Pipeline>(
        m_detectorOk ? m_detector.get() : nullptr,
        m_recognizerOk ? m_recognizer.get() : nullptr);
    m_pipeline->setCaptureEnabled(m_captureEnabled);
    connect(m_pipeline.get(), &Pipeline::faceSighting,
            this, &AppController::onFaceSighting, Qt::QueuedConnection);
    connect(m_pipeline.get(), &Pipeline::framePending,
            this, &AppController::onFramePending, Qt::QueuedConnection);
    connect(m_pipeline.get(), &Pipeline::captureFpsChanged,
            this, &AppController::onCaptureFps, Qt::QueuedConnection);
    connect(m_pipeline.get(), &Pipeline::inferenceFpsChanged,
            this, &AppController::onInferenceFps, Qt::QueuedConnection);
    connect(m_pipeline.get(), &Pipeline::error,
            this, &AppController::onCaptureError, Qt::QueuedConnection);

    refreshCameras();
}

AppController::~AppController()
{
    stopCapture();
}

void AppController::loadSettings()
{
    QSettings s;
    m_backend = static_cast<InferenceBackend>(
        s.value(QStringLiteral("inference/backend"),
                static_cast<int>(InferenceBackend::Auto)).toInt());
    m_captureEnabled = s.value(QStringLiteral("capture/enabled"), false).toBool();
    // QA/headless override: HPB_CAPTURE=1 forces face capture on for a sweep run
    // without depending on persisted UI state (default remains OFF for privacy).
    if (qEnvironmentVariableIntValue("HPB_CAPTURE") == 1)
        m_captureEnabled = true;

    BlurParams& b = m_blurParams;
    b.enabled      = s.value(QStringLiteral("blur/enabled"), b.enabled).toBool();
    b.style        = static_cast<BlurStyle>(
                        s.value(QStringLiteral("blur/style"), int(b.style)).toInt());
    b.shape        = static_cast<MaskShape>(
                        s.value(QStringLiteral("blur/shape"), int(b.shape)).toInt());
    b.strength     = s.value(QStringLiteral("blur/strength"), b.strength).toFloat();
    b.feather      = s.value(QStringLiteral("blur/feather"), b.feather).toFloat();
    b.roiPadding   = s.value(QStringLiteral("blur/roiPadding"), b.roiPadding).toFloat();
    b.blurAllFaces = s.value(QStringLiteral("blur/blurAll"), b.blurAllFaces).toBool();
}

void AppController::saveSettings() const
{
    QSettings s;
    s.setValue(QStringLiteral("inference/backend"), static_cast<int>(m_backend));
    const BlurParams& b = m_blurParams;
    s.setValue(QStringLiteral("blur/enabled"), b.enabled);
    s.setValue(QStringLiteral("blur/style"), int(b.style));
    s.setValue(QStringLiteral("blur/shape"), int(b.shape));
    s.setValue(QStringLiteral("blur/strength"), b.strength);
    s.setValue(QStringLiteral("blur/feather"), b.feather);
    s.setValue(QStringLiteral("blur/roiPadding"), b.roiPadding);
    s.setValue(QStringLiteral("blur/blurAll"), b.blurAllFaces);
}

void AppController::refreshCameras()
{
    m_cameras = CameraEnumerator::enumerate();
    emit camerasChanged();
}

void AppController::setStatus(Status status, const QString& message)
{
    m_status = status;
    m_statusMessage = message;
    emit statusChanged(status, message);
}

void AppController::openCamera(int deviceIndex, int width, int height, double fps)
{
    const bool wasRunning = m_running;
    stopCapture();
    m_source.reset();

    setStatus(Status::Connecting, QStringLiteral("Connecting…"));

    QString name = QStringLiteral("Camera %1").arg(deviceIndex);
    for (const auto& cam : m_cameras) {
        if (cam.index == deviceIndex) { name = cam.friendlyName; break; }
    }

    auto src = std::make_unique<CameraFrameSource>(
        deviceIndex, name.toStdString(), width, height, fps);

    if (!src->open()) {
        setStatus(Status::Error, QStringLiteral("Could not open \"%1\".").arg(name));
        emit sourceChanged(nullptr);
        return;
    }

    cv::Mat probe;
    bool gotFrame = false;
    for (int i = 0; i < 12 && !gotFrame; ++i)
        gotFrame = src->read(probe);

    const int aw = src->width(), ah = src->height();
    const double af = src->fps();

    m_source = std::move(src);
    emit sourceChanged(m_source.get());

    if (gotFrame)
        setStatus(Status::Connected,
                  QStringLiteral("Connected · %1 · %2 × %3 @ %4 fps")
                      .arg(name).arg(aw).arg(ah).arg(af, 0, 'f', 0));
    else
        setStatus(Status::NoSignal,
                  QStringLiteral("\"%1\" opened but is sending no frames.").arg(name));

    if (wasRunning && m_source)
        startCapture();
}

void AppController::openVideoFile(const QString& path)
{
    const bool wasRunning = m_running;
    stopCapture();
    m_source.reset();

    setStatus(Status::Connecting, QStringLiteral("Opening file…"));

    auto src = std::make_unique<VideoFileFrameSource>(path.toStdString(), /*loop*/ true);
    if (!src->open()) {
        setStatus(Status::Error, QStringLiteral("Could not open video file."));
        emit sourceChanged(nullptr);
        return;
    }

    cv::Mat probe;
    const bool gotFrame = src->read(probe);
    const int aw = src->width(), ah = src->height();
    const double af = src->fps();
    const QString name = QString::fromStdString(src->name());

    m_source = std::move(src);
    emit sourceChanged(m_source.get());

    if (gotFrame)
        setStatus(Status::Connected,
                  QStringLiteral("Connected · %1 · %2 × %3 @ %4 fps")
                      .arg(name).arg(aw).arg(ah).arg(af, 0, 'f', 0));
    else
        setStatus(Status::Error, QStringLiteral("Video file has no readable frames."));

    if (wasRunning && m_source)
        startCapture();
}

void AppController::startCapture()
{
    if (m_running || !m_source)
        return;
    // New session: track ids restart, so drop stale track→user links.
    if (m_userBank)
        m_userBank->beginSession();
    m_trackUser.clear();
    m_pipeline->start(m_source.get());
    m_running = true;
    emit runningChanged(true);
}

void AppController::stopCapture()
{
    if (m_pipeline)
        m_pipeline->stop();
    if (m_running) {
        m_running = false;
        emit runningChanged(false);
    }
    m_captureFps = m_inferenceFps = m_lastRenderMs = m_lastE2EMs = 0.0;
}

void AppController::onFramePending()
{
    FramePacket pkt;
    if (m_pipeline && m_pipeline->takeLatest(pkt)) {
        m_lastFaces = pkt.faces.size();
        emit frameReady(pkt);
    }
}

void AppController::onCaptureError(const QString& message)
{
    stopCapture();
    setStatus(Status::NoSignal, message);
}

void AppController::onCaptureFps(double fps)
{
    m_captureFps = fps;
    emit captureFpsChanged(fps);
}

void AppController::onInferenceFps(double fps)
{
    m_inferenceFps = fps;
    emit inferenceFpsChanged(fps);
}

void AppController::reportRenderMetrics(double endToEndMs, double renderMs)
{
    m_lastE2EMs = endToEndMs;
    m_lastRenderMs = renderMs;

    if (m_metricsFile) {
        const QString line = QStringLiteral("%1,%2,%3,%4,%5,%6,%7,%8,%9,%10\n")
            .arg(QDateTime::currentMSecsSinceEpoch())
            .arg(m_captureFps, 0, 'f', 2).arg(m_inferenceFps, 0, 'f', 2)
            .arg(lastInferenceMs(), 0, 'f', 3).arg(renderMs, 0, 'f', 3)
            .arg(endToEndMs, 0, 'f', 3)
            .arg(captureQueueDepth()).arg(renderQueueDepth())
            .arg(m_lastFaces).arg(activeBackendName());
        m_metricsFile->write(line.toUtf8());
    }
}

void AppController::enableMetricsLog(const QString& csvPath)
{
    m_metricsFile = std::make_unique<QFile>(csvPath);
    if (m_metricsFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        m_metricsFile->write("wall_ms,capture_fps,inference_fps,inference_ms,"
                             "render_ms,e2e_ms,cap_q,render_q,faces,backend\n");
    else
        m_metricsFile.reset();
}

int AppController::captureQueueDepth() const
{
    return m_pipeline ? m_pipeline->captureQueueDepth() : 0;
}

int AppController::renderQueueDepth() const
{
    return m_pipeline ? m_pipeline->renderQueueDepth() : 0;
}

double AppController::lastInferenceMs() const
{
    return m_pipeline ? m_pipeline->lastInferenceMs() : -1.0;
}

void AppController::setBlurParams(const BlurParams& params)
{
    m_blurParams = params;
    emit blurParamsChanged(m_blurParams);
}

void AppController::setBlurStrength(double s)
{
    m_blurParams.strength = static_cast<float>(std::clamp(s, 0.0, 1.0));
    emit blurParamsChanged(m_blurParams);
}

void AppController::setBlurEnabled(bool enabled)
{
    m_blurParams.enabled = enabled;
    emit blurParamsChanged(m_blurParams);
}

void AppController::setBlurStyle(BlurStyle style)
{
    m_blurParams.style = style;
    emit blurParamsChanged(m_blurParams);
}

void AppController::setMaskShape(MaskShape shape)
{
    m_blurParams.shape = shape;
    emit blurParamsChanged(m_blurParams);
}

void AppController::setFeather(double f)
{
    m_blurParams.feather = static_cast<float>(std::clamp(f, 0.0, 1.0));
    emit blurParamsChanged(m_blurParams);
}

void AppController::setRoiPadding(double p)
{
    m_blurParams.roiPadding = static_cast<float>(std::clamp(p, 0.0, 0.8));
    emit blurParamsChanged(m_blurParams);
}

void AppController::setBlurAllFaces(bool all)
{
    m_blurParams.blurAllFaces = all;
    emit blurParamsChanged(m_blurParams);
}

void AppController::setCaptureEnabled(bool on)
{
    if (on == m_captureEnabled)
        return;
    m_captureEnabled = on;
    if (m_pipeline)
        m_pipeline->setCaptureEnabled(on && m_recognizerOk);
    if (!on)
        m_trackUser.clear();
    QSettings().setValue(QStringLiteral("capture/enabled"), on);
    emit captureEnabledChanged(on);
}

void AppController::onFaceSighting(int trackId, const cv::Mat& embedding,
                                  const cv::Mat& crop, qint64 nowMs, float quality)
{
    if (!m_userBank)
        return;
    const int userId = m_userBank->observe(trackId, embedding, crop, nowMs, quality);
    if (userId < 0)
        return;
    m_trackUser.insert(trackId, userId);
    emit userIdentified(trackId, userId, m_userBank->nameFor(userId));
}

QString AppController::nameForTrack(int trackId) const
{
    if (!m_userBank)
        return QString();
    auto it = m_trackUser.constFind(trackId);
    if (it == m_trackUser.constEnd())
        return QString();
    return m_userBank->nameFor(it.value());
}

QString AppController::activeBackendName() const
{
    if (m_detector && m_detectorOk)
        return QString::fromUtf8(m_detector->backendName());
    return QStringLiteral("none");
}

void AppController::setBackend(InferenceBackend backend)
{
    if (backend == m_backend)
        return;
    m_backend = backend;
    if (!m_detectorOk || m_modelPath.empty()) {
        emit backendChanged(activeBackendName());
        return;
    }
    const bool wasRunning = m_running;
    stopCapture();                              // detector is used by the inference thread
    m_detector->load(m_modelPath, m_backend, 0.6f, 0.3f, 100);
    emit backendChanged(activeBackendName());
    if (wasRunning && m_source)
        startCapture();
}

void AppController::stop()
{
    stopCapture();
    if (m_source) {
        m_source->close();
        m_source.reset();
        emit sourceChanged(nullptr);
    }
    setStatus(Status::Idle, QStringLiteral("Idle"));
}

} // namespace hpb
