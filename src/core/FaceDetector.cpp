#include "core/FaceDetector.h"
#include "core/OrtYuNet.h"

#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/core/ocl.hpp>
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <QtGlobal>

namespace hpb {

FaceDetector::FaceDetector() = default;
FaceDetector::~FaceDetector() = default;

bool FaceDetector::loadCv(const std::string& modelPath, bool openCL)
{
    const int backendId = cv::dnn::DNN_BACKEND_OPENCV;
    const int targetId  = openCL ? cv::dnn::DNN_TARGET_OPENCL_FP16
                                 : cv::dnn::DNN_TARGET_CPU;
    try {
        m_cv = cv::FaceDetectorYN::create(modelPath, "", cv::Size(320, 320),
                                          m_score, m_nms, m_topK, backendId, targetId);
    } catch (const cv::Exception&) {
        m_cv.reset();
        return false;
    }
    return static_cast<bool>(m_cv);
}

bool FaceDetector::load(const std::string& modelPath, InferenceBackend backend,
                        float scoreThreshold, float nmsThreshold, int topK)
{
    m_cv.reset();
    m_ort.reset();
    m_inputSize = cv::Size(0, 0);
    m_score = scoreThreshold;
    m_nms = nmsThreshold;
    m_topK = topK;
    m_activeName = "none";

    if (modelPath.empty() || !std::filesystem::exists(modelPath))
        return false;

    const bool wantDml = (backend == InferenceBackend::Auto ||
                          backend == InferenceBackend::DirectML);

    // 1) Try ONNX Runtime + DirectML.
    if (wantDml) {
        auto ort = std::make_unique<OrtYuNet>();
        if (ort->load(modelPath, m_score, m_nms)) {
            m_ort = std::move(ort);
            m_activeName = "GPU (DirectML)";
            return true;
        }
    }

    // 2) OpenCL-FP16 (Auto only; DirectML falls back to CPU per its contract).
    if (backend == InferenceBackend::Auto && cv::ocl::haveOpenCL()) {
        if (loadCv(modelPath, /*openCL*/ true)) {
            m_activeName = "GPU (OpenCL FP16)";
            return true;
        }
    }

    // 3) CPU.
    if (loadCv(modelPath, /*openCL*/ false)) {
        m_activeName = "CPU";
        return true;
    }
    return false;
}

bool FaceDetector::isLoaded() const
{
    return m_ort != nullptr || static_cast<bool>(m_cv);
}

std::vector<FaceBox> FaceDetector::detect(const cv::Mat& bgr)
{
    if (bgr.empty())
        return {};

    if (m_ort)
        return m_ort->detect(bgr);   // ORT resizes to its fixed input internally

    if (!m_cv)
        return {};

    // OpenCV path: a STABLE downscale every frame (no periodic full-res spike).
    constexpr int kLongSide = 416;
    const int longSide = std::max(bgr.cols, bgr.rows);
    float scale = 1.0f;
    cv::Mat img = bgr;
    if (longSide > kLongSide) {
        scale = float(kLongSide) / longSide;
        cv::resize(bgr, img, cv::Size(std::lround(bgr.cols * scale),
                                      std::lround(bgr.rows * scale)));
    }

    std::vector<FaceBox> result;
    if (img.size() != m_inputSize) {
        m_cv->setInputSize(img.size());
        m_inputSize = img.size();
    }
    cv::Mat faces;
    m_cv->detect(img, faces);
    if (faces.empty())
        return result;

    const float inv = 1.0f / scale;
    result.reserve(faces.rows);
    for (int i = 0; i < faces.rows; ++i) {
        const float* row = faces.ptr<float>(i);
        FaceBox box;
        box.x = row[0] * inv; box.y = row[1] * inv;
        box.w = row[2] * inv; box.h = row[3] * inv;
        for (int k = 0; k < 10; ++k)
            box.lm[k] = row[4 + k] * inv;
        box.score = row[14];
        result.push_back(box);
    }
    return result;
}

} // namespace hpb
