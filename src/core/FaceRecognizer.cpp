#include "core/FaceRecognizer.h"

#include <opencv2/dnn.hpp>
#include <filesystem>
#include <cmath>
#include <algorithm>

namespace hpb {

bool FaceRecognizer::load(const std::string& modelPath, bool useOpenCL)
{
    m_sf.reset();
    if (modelPath.empty() || !std::filesystem::exists(modelPath))
        return false;
    const int backend = cv::dnn::DNN_BACKEND_OPENCV;
    const int target  = useOpenCL ? cv::dnn::DNN_TARGET_OPENCL : cv::dnn::DNN_TARGET_CPU;
    try {
        m_sf = cv::FaceRecognizerSF::create(modelPath, "", backend, target);
    } catch (const cv::Exception&) {
        m_sf.reset();
        return false;
    }
    return static_cast<bool>(m_sf);
}

cv::Mat FaceRecognizer::faceRow(const FaceBox& f)
{
    // SFace::alignCrop expects a YuNet detection row: [x,y,w,h, 5*(x,y)] = 14 values.
    cv::Mat row(1, 14, CV_32F);
    float* p = row.ptr<float>(0);
    p[0] = f.x; p[1] = f.y; p[2] = f.w; p[3] = f.h;
    for (int i = 0; i < 10; ++i)
        p[4 + i] = f.lm[i];
    return row;
}

cv::Mat FaceRecognizer::alignCrop(const cv::Mat& bgr, const FaceBox& face) const
{
    if (!m_sf || bgr.empty())
        return {};
    cv::Mat aligned;
    try {
        m_sf->alignCrop(bgr, faceRow(face), aligned);
    } catch (const cv::Exception&) {
        return {};
    }
    return aligned;
}

cv::Mat FaceRecognizer::embed(const cv::Mat& alignedCrop) const
{
    if (!m_sf || alignedCrop.empty())
        return {};
    cv::Mat feat;
    try {
        m_sf->feature(alignedCrop, feat);
        feat = feat.clone();                 // detach from internal buffer
        cv::normalize(feat, feat);           // L2-normalize for cosine compares
    } catch (const cv::Exception&) {
        return {};
    }
    return feat;
}

cv::Mat FaceRecognizer::embedFace(const cv::Mat& bgr, const FaceBox& face) const
{
    const cv::Mat aligned = alignCrop(bgr, face);
    if (aligned.empty())
        return {};
    return embed(aligned);
}

float FaceRecognizer::cosine(const cv::Mat& a, const cv::Mat& b)
{
    if (a.empty() || b.empty() || a.total() != b.total())
        return -1.0f;
    return static_cast<float>(a.dot(b) /
        (cv::norm(a) * cv::norm(b) + 1e-6));
}

float FaceRecognizer::frontality(const FaceBox& f)
{
    // Landmarks: 0 rightEye, 1 leftEye, 2 nose, 3 rightMouth, 4 leftMouth (x,y pairs).
    const float rex = f.lm[0], rey = f.lm[1];
    const float lex = f.lm[2], ley = f.lm[3];
    const float nx  = f.lm[4], ny  = f.lm[5];
    const float eyeDist = std::hypot(lex - rex, ley - rey);
    if (eyeDist < 1.0f)
        return 0.0f;

    // Yaw: nose should sit at the horizontal midpoint of the eyes.
    const float eyeMidX = 0.5f * (rex + lex);
    const float yaw = std::abs(nx - eyeMidX) / eyeDist;          // 0 frontal
    // Roll: eye line should be roughly level relative to its length.
    const float roll = std::abs(ley - rey) / eyeDist;
    // Vertical sanity: nose below the eye line.
    const float eyeMidY = 0.5f * (rey + ley);
    const float noseDrop = (ny - eyeMidY) / eyeDist;             // expect > 0

    float q = 1.0f;
    q -= std::min(1.0f, yaw / 0.55f);     // strong penalty for profile
    q -= 0.5f * std::min(1.0f, roll / 0.6f);
    if (noseDrop < 0.1f) q -= 0.3f;       // nose not clearly below eyes → odd pose
    return std::clamp(q, 0.0f, 1.0f);
}

} // namespace hpb
