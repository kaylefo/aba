#include "core/OrtYuNet.h"

#include <opencv2/imgproc.hpp>
#include <opencv2/dnn.hpp>
#include <dml_provider_factory.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <QtGlobal>

namespace hpb {

OrtYuNet::OrtYuNet() = default;

bool OrtYuNet::load(const std::string& modelPath, float scoreThreshold, float nmsThreshold)
{
    m_score = scoreThreshold;
    m_nms   = nmsThreshold;
    m_ok    = false;

    try {
        m_env = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "HPB-YuNet");

        Ort::SessionOptions opts;
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        // DirectML requires sequential execution and no memory pattern.
        opts.DisableMemPattern();
        opts.SetExecutionMode(ORT_SEQUENTIAL);
        Ort::ThrowOnError(OrtSessionOptionsAppendExecutionProvider_DML(opts, 0));

        const std::wstring wpath(modelPath.begin(), modelPath.end());
        m_session = std::make_unique<Ort::Session>(*m_env, wpath.c_str(), opts);

        m_inputName = m_session->GetInputNameAllocated(0, m_alloc).get();

        // YuNet 2023mar has a FIXED [1,3,640,640] input — read it (fall back 640).
        const auto shape = m_session->GetInputTypeInfo(0)
                               .GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() == 4) {
            if (shape[2] > 0) m_netH = static_cast<int>(shape[2]);
            if (shape[3] > 0) m_netW = static_cast<int>(shape[3]);
        }

        const size_t outCount = m_session->GetOutputCount();
        m_outputNames.clear();
        for (size_t i = 0; i < outCount; ++i)
            m_outputNames.emplace_back(m_session->GetOutputNameAllocated(i, m_alloc).get());

        // IoBinding: bind a reusable host input buffer + outputs once, reuse per frame.
        try {
            m_inputBuf.assign(size_t(3) * m_netW * m_netH, 0.0f);
            Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            const std::array<int64_t, 4> shape{1, 3, m_netH, m_netW};
            m_inputValue = Ort::Value::CreateTensor<float>(
                mem, m_inputBuf.data(), m_inputBuf.size(), shape.data(), shape.size());
            m_binding = std::make_unique<Ort::IoBinding>(*m_session);
            m_binding->BindInput(m_inputName.c_str(), m_inputValue);
            for (const auto& n : m_outputNames)
                m_binding->BindOutput(n.c_str(), mem);
            // NOTE: DML IoBinding with CPU-bound outputs returned empty results
            // (broke detection). The plain Run() path is already fast (~5-14 ms),
            // so keep binding disabled until validated. Set true to re-enable.
            m_useBinding = false;
        } catch (const Ort::Exception&) {
            m_binding.reset();
            m_useBinding = false;
        }

        m_ok = true;
    } catch (const Ort::Exception& e) {
        qWarning("HPB OrtYuNet/DirectML load failed: %s", e.what());
        m_session.reset();
        m_env.reset();
        m_ok = false;
    }
    return m_ok;
}

std::vector<FaceBox> OrtYuNet::detect(const cv::Mat& bgr)
{
    std::vector<FaceBox> result;
    if (!m_ok || bgr.empty())
        return result;

    // The model input is fixed (e.g. 640x640). Resize while PRESERVING ASPECT
    // RATIO (letterbox) — a plain squash to 640x640 anamorphically distorts the
    // face, which silently corrupts the predicted landmark constellation and thus
    // SFace alignment/embeddings (the recognition-accuracy killer). Pad the short
    // side symmetrically, then undo scale+pad when mapping detections back.
    const int origW = bgr.cols, origH = bgr.rows;
    const int netW = m_netW, netH = m_netH;
    cv::Mat input;
    float scale = 1.0f;
    int padX = 0, padY = 0;
    if (netW == origW && netH == origH) {
        input = bgr;                       // exact fit, no work
    } else {
        scale = std::min(float(netW) / origW, float(netH) / origH);
        const int newW = std::max(1, int(std::lround(origW * scale)));
        const int newH = std::max(1, int(std::lround(origH * scale)));
        padX = (netW - newW) / 2;
        padY = (netH - newH) / 2;
        input = cv::Mat::zeros(netH, netW, bgr.type());   // black borders
        cv::Mat roi = input(cv::Rect(padX, padY, newW, newH));
        cv::resize(bgr, roi, cv::Size(newW, newH));
    }
    // Net-pixel -> source-pixel: subtract pad, divide by the single scale.
    const float inv = scale > 1e-6f ? 1.0f / scale : 1.0f;

    // BGR planar NCHW float (raw pixel values, no normalisation — YuNet spec).
    // Fill the reusable bound buffer when IoBinding is active, else a local blob.
    std::vector<float> localBlob;
    float* blob = m_useBinding ? m_inputBuf.data()
                              : (localBlob.assign(size_t(3) * netW * netH, 0.0f),
                                 localBlob.data());
    const size_t plane = static_cast<size_t>(netW) * netH;
    for (int y = 0; y < netH; ++y) {
        const cv::Vec3b* row = input.ptr<cv::Vec3b>(y);
        for (int x = 0; x < netW; ++x) {
            const size_t p = static_cast<size_t>(y) * netW + x;
            blob[0 * plane + p] = row[x][0];
            blob[1 * plane + p] = row[x][1];
            blob[2 * plane + p] = row[x][2];
        }
    }

    std::vector<Ort::Value> outputs;
    try {
        if (m_useBinding) {
            m_session->Run(Ort::RunOptions{nullptr}, *m_binding);
            outputs = m_binding->GetOutputValues();
        } else {
            const std::array<int64_t, 4> shape{1, 3, netH, netW};
            Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
                mem, blob, size_t(3) * netW * netH, shape.data(), shape.size());
            const char* inNames[] = {m_inputName.c_str()};
            std::vector<const char*> outNames;
            outNames.reserve(m_outputNames.size());
            for (const auto& n : m_outputNames)
                outNames.push_back(n.c_str());
            outputs = m_session->Run(Ort::RunOptions{nullptr}, inNames, &inputTensor, 1,
                                     outNames.data(), outNames.size());
        }
    } catch (const Ort::Exception&) {
        return result;
    }

    // name -> float* output
    std::map<std::string, const float*> out;
    for (size_t i = 0; i < outputs.size(); ++i)
        out[m_outputNames[i]] = outputs[i].GetTensorData<float>();

    auto get = [&](const std::string& name) -> const float* {
        auto it = out.find(name);
        return it == out.end() ? nullptr : it->second;
    };

    std::vector<cv::Rect2d> boxes;
    std::vector<float>      scores;
    std::vector<FaceBox>    candidates;

    const int strides[] = {8, 16, 32};
    for (int s : strides) {
        const std::string suf = "_" + std::to_string(s);
        const float* cls  = get("cls" + suf);
        const float* obj  = get("obj" + suf);
        const float* bbox = get("bbox" + suf);
        const float* kps  = get("kps" + suf);
        if (!cls || !obj || !bbox || !kps)
            continue;

        const int cols = netW / s;
        const int rows = netH / s;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const int idx = r * cols + c;
                const float clsv = std::clamp(cls[idx], 0.0f, 1.0f);
                const float objv = std::clamp(obj[idx], 0.0f, 1.0f);
                const float score = std::sqrt(clsv * objv);
                if (score < m_score)
                    continue;

                const float* b = bbox + idx * 4;
                const float cx = (c + b[0]) * s;
                const float cy = (r + b[1]) * s;
                const float w  = std::exp(b[2]) * s;
                const float h  = std::exp(b[3]) * s;

                FaceBox face;
                face.x = (cx - w * 0.5f - padX) * inv;
                face.y = (cy - h * 0.5f - padY) * inv;
                face.w = w * inv;
                face.h = h * inv;
                face.score = score;
                const float* k = kps + idx * 10;
                for (int j = 0; j < 5; ++j) {
                    face.lm[2 * j]     = ((c + k[2 * j])     * s - padX) * inv;
                    face.lm[2 * j + 1] = ((r + k[2 * j + 1]) * s - padY) * inv;
                }
                candidates.push_back(face);
                boxes.emplace_back(face.x, face.y, face.w, face.h);
                scores.push_back(score);
            }
        }
    }

    std::vector<int> keep;
    cv::dnn::NMSBoxes(boxes, scores, m_score, m_nms, keep, 1.0f, 100);
    result.reserve(keep.size());
    for (int i : keep)
        result.push_back(candidates[i]);
    return result;
}

} // namespace hpb
