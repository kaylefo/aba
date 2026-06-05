#pragma once

#include "core/Detection.h"
#include "core/InferenceBackend.h"

#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>
#include <memory>
#include <string>
#include <vector>

namespace hpb {

class OrtYuNet;

/**
 * Face detection with OpenCV YuNet, runnable on several backends:
 *   - CPU            : cv::FaceDetectorYN, OpenCV/CPU target
 *   - OpenCL-FP16    : cv::FaceDetectorYN on the GPU via OpenCL (no new deps)
 *   - DirectML       : the YuNet .onnx through ONNX Runtime + DirectML (OrtYuNet)
 *
 * load() resolves the requested backend (Auto picks DirectML → OpenCL → CPU)
 * and reports the one actually active via activeBackendName().
 */
class FaceDetector {
public:
    FaceDetector();
    ~FaceDetector();

    bool load(const std::string& modelPath,
              InferenceBackend backend = InferenceBackend::Auto,
              float scoreThreshold = 0.6f,
              float nmsThreshold = 0.3f,
              int   topK = 100);

    bool isLoaded() const;

    /// Detect faces in a BGR frame; boxes are in frame-pixel coordinates.
    std::vector<FaceBox> detect(const cv::Mat& bgr);

    const char* backendName() const { return m_activeName.c_str(); }

private:
    bool loadCv(const std::string& modelPath, bool openCL);

    cv::Ptr<cv::FaceDetectorYN> m_cv;
    std::unique_ptr<OrtYuNet>   m_ort;
    cv::Size    m_inputSize{0, 0};
    std::string m_activeName = "none";

    float m_score = 0.6f;
    float m_nms   = 0.3f;
    int   m_topK  = 100;
};

} // namespace hpb
