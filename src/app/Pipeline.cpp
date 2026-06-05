#include "app/Pipeline.h"

#include "core/FrameSource.h"
#include "core/FaceDetector.h"
#include "core/FaceRecognizer.h"
#include "core/Clock.h"

#include <opencv2/imgproc.hpp>
#include <QElapsedTimer>
#include <QDateTime>
#include <chrono>
#include <algorithm>
#include <cmath>

namespace hpb {

Pipeline::Pipeline(FaceDetector* detector, FaceRecognizer* recognizer, QObject* parent)
    : QObject(parent)
    , m_detector(detector)
    , m_recognizer(recognizer)
{
}

Pipeline::~Pipeline()
{
    stop();
}

void Pipeline::start(FrameSource* source)
{
    if (m_running || !source)
        return;
    m_source = source;
    m_stop.store(false);
    m_capQ.reset();
    m_renderQ.reset();
    m_tracker.reset();
    m_lastEmbedMs.clear();

    m_capThread = std::thread(&Pipeline::captureLoop, this);
    m_infThread = std::thread(&Pipeline::inferenceLoop, this);
    m_running = true;
}

void Pipeline::stop()
{
    if (!m_running)
        return;
    m_stop.store(true);
    m_capQ.stop();
    m_renderQ.stop();
    if (m_capThread.joinable())
        m_capThread.join();
    if (m_infThread.joinable())
        m_infThread.join();
    m_running = false;
    m_lastInferenceMs.store(-1.0);
}

void Pipeline::captureLoop()
{
    const bool   pace = (m_source->kind() == SourceKind::File);
    const double fps  = m_source->fps() > 0.0 ? m_source->fps() : 30.0;
    const qint64 intervalNs = pace ? static_cast<qint64>(1.0e9 / fps) : 0;

    QElapsedTimer fpsTimer;
    fpsTimer.start();
    int frames = 0;
    int failures = 0;

    while (!m_stop.load()) {
        const qint64 loopStart = steadyNowNs();

        cv::Mat frame;
        if (!m_source->read(frame) || frame.empty()) {
            if (++failures > 90) {
                emit error(QStringLiteral("The source stopped delivering frames."));
                m_stop.store(true);
                m_capQ.stop();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
            continue;
        }
        failures = 0;

        FramePacket pkt;
        pkt.image     = frame.clone();
        pkt.captureNs = steadyNowNs();
        m_capQ.push(std::move(pkt));

        if (++frames; fpsTimer.elapsed() >= 500) {
            emit captureFpsChanged(frames * 1000.0 / fpsTimer.elapsed());
            frames = 0;
            fpsTimer.restart();
        }

        if (intervalNs > 0) {
            const qint64 remain = intervalNs - (steadyNowNs() - loopStart);
            if (remain > 0)
                std::this_thread::sleep_for(std::chrono::nanoseconds(remain));
        }
    }
}

void Pipeline::inferenceLoop()
{
    QElapsedTimer fpsTimer;
    fpsTimer.start();
    int frames = 0;
    qint64 lastInfNs = 0;

    while (!m_stop.load()) {
        FramePacket pkt;
        if (!m_capQ.pop(pkt))
            break;                      // stopped
        if (m_stop.load())
            break;

        if (m_detector && m_detector->isLoaded()) {
            const qint64 t0 = steadyNowNs();

            // Detection sizing is handled inside FaceDetector per backend (ORT runs
            // at its fixed 640; the OpenCV path uses a stable downscale every frame),
            // so there is no periodic full-res pass and thus no latency spikes.
            std::vector<FaceBox> dets = m_detector->detect(pkt.image);

            const qint64 nowNs = steadyNowNs();
            const double dt = lastInfNs ? (nowNs - lastInfNs) / 1.0e9 : 1.0 / 30.0;
            lastInfNs = nowNs;

            const std::vector<FaceBox> faces = m_tracker.update(dets, dt);
            const double infMs = (steadyNowNs() - t0) / 1.0e6;
            pkt.inferenceMs = infMs;
            m_lastInferenceMs.store(infMs);
            pkt.faces.reserve(static_cast<int>(faces.size()));
            for (const FaceBox& f : faces)
                pkt.faces.push_back(f);

            // Face capture / re-ID: embed new-or-stale tracks (bounded per frame),
            // gated by a quality score so only good faces enrol.
            if (m_captureEnabled.load() && m_recognizer && m_recognizer->isLoaded()) {
                const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
                constexpr qint64 kStaleMs = 2500;
                int embedded = 0;
                for (const FaceBox& f : faces) {
                    if (embedded >= 2) break;
                    if (!f.confirmed)
                        continue;   // decoupled gate: blur covers all faces, but only a
                                    // CONFIRMED track (>=2 hits) may enroll an identity
                    const qint64 last = m_lastEmbedMs.value(f.id, 0);
                    if (last != 0 && nowMs - last < kStaleMs)
                        continue;

                    // --- Quality factors (each 0..1) ---
                    const float shortSide = std::min(f.w, f.h);
                    const float sizeQ  = std::clamp((shortSide - 48.0f) / 90.0f, 0.0f, 1.0f);
                    const float scoreQ = std::clamp((f.score - 0.6f) / 0.35f, 0.0f, 1.0f);
                    const float frontQ = FaceRecognizer::frontality(f);
                    if (sizeQ <= 0.0f)
                        continue;   // face too small to be useful

                    const cv::Mat crop = m_recognizer->alignCrop(pkt.image, f);
                    if (crop.empty())
                        continue;
                    // Sharpness of the crop (reject motion blur).
                    cv::Mat g, lap; cv::Scalar mu, sd;
                    cv::cvtColor(crop, g, cv::COLOR_BGR2GRAY);
                    cv::Laplacian(g, lap, CV_64F);
                    cv::meanStdDev(lap, mu, sd);
                    const float sharpQ = std::clamp(float(sd[0] * sd[0]) / 120.0f, 0.0f, 1.0f);

                    const float quality = sizeQ * 0.30f + scoreQ * 0.25f
                                        + frontQ * 0.30f + sharpQ * 0.15f;
                    if (quality < 0.35f)
                        continue;   // below usable gate

                    const cv::Mat emb = m_recognizer->embed(crop);
                    if (!emb.empty()) {
                        m_lastEmbedMs[f.id] = nowMs;
                        emit faceSighting(f.id, emb.clone(), crop.clone(), nowMs, quality);
                        ++embedded;
                    }
                }
            }
        }

        m_renderQ.push(std::move(pkt));
        emit framePending();

        if (++frames; fpsTimer.elapsed() >= 500) {
            emit inferenceFpsChanged(frames * 1000.0 / fpsTimer.elapsed());
            frames = 0;
            fpsTimer.restart();
        }
    }
}

} // namespace hpb
