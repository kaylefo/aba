#pragma once

#include "core/Detection.h"

#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>
#include <string>

namespace hpb {

/**
 * Face recognition with OpenCV SFace (cv::FaceRecognizerSF). Given a frame and a
 * detected face (box + 5 landmarks), it aligns/crops to 112×112 and produces a
 * 128-D L2-normalized embedding that is invariant to clothing/background and
 * fairly robust to look changes — enabling re-identification of the same person.
 *
 * Model: face_recognition_sface_2021dec.onnx (OpenCV Zoo, see tools/get-model.ps1).
 */
class FaceRecognizer {
public:
    bool load(const std::string& modelPath, bool useOpenCL);
    bool isLoaded() const { return static_cast<bool>(m_sf); }

    /// Aligned 112×112 crop for the given face (for the profile photo). Empty on failure.
    cv::Mat alignCrop(const cv::Mat& bgr, const FaceBox& face) const;

    /// 128-D embedding from an aligned crop (or compute from frame+face). Empty on failure.
    cv::Mat embed(const cv::Mat& alignedCrop) const;
    cv::Mat embedFace(const cv::Mat& bgr, const FaceBox& face) const;

    /// Cosine similarity between two embeddings (both should be L2-normalized).
    static float cosine(const cv::Mat& a, const cv::Mat& b);

    /// Frontality in [0,1] from the 5 landmarks (1 = looking straight at camera,
    /// →0 for extreme yaw/roll). Used to gate enrollment quality.
    static float frontality(const FaceBox& face);

    /// SFace's recommended cosine match threshold.
    static constexpr float kCosineThreshold = 0.363f;

private:
    static cv::Mat faceRow(const FaceBox& face);   // YuNet-style 1×15 row
    cv::Ptr<cv::FaceRecognizerSF> m_sf;
};

} // namespace hpb
