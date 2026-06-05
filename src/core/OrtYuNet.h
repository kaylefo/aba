#pragma once

#include "core/Detection.h"

#include <opencv2/core.hpp>
#include <onnxruntime_cxx_api.h>
#include <string>
#include <vector>
#include <memory>

namespace hpb {

/**
 * YuNet face detector running through ONNX Runtime with the DirectML execution
 * provider (GPU on any DX12 device). Reproduces YuNet's decode: per-stride
 * (8/16/32) priors → boxes + 5 landmarks, score = sqrt(cls*obj), then NMS.
 * load() returns false if the model or the DirectML EP can't be initialised,
 * letting the caller fall back to CPU.
 *
 * This ORT session wrapper is the reusable GPU-inference seam for future models.
 */
class OrtYuNet {
public:
    OrtYuNet();
    bool load(const std::string& modelPath, float scoreThreshold, float nmsThreshold);
    std::vector<FaceBox> detect(const cv::Mat& bgr);

private:
    std::unique_ptr<Ort::Env>       m_env;
    std::unique_ptr<Ort::Session>   m_session;
    std::unique_ptr<Ort::IoBinding> m_binding;
    Ort::Value                      m_inputValue{nullptr};
    std::vector<float>              m_inputBuf;
    bool                            m_useBinding = false;
    Ort::AllocatorWithDefaultOptions m_alloc;

    std::string              m_inputName;
    std::vector<std::string> m_outputNames;
    int                      m_netW = 640;   // model's fixed input size
    int                      m_netH = 640;

    float m_score = 0.6f;
    float m_nms   = 0.3f;
    bool  m_ok    = false;
};

} // namespace hpb
