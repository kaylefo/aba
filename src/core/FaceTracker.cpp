#include "core/FaceTracker.h"

#include <algorithm>
#include <cmath>

namespace hpb {

namespace {

FaceBox boxFromState(const cv::Mat& s, float score, const float lm[10], double dtSeconds)
{
    const float cx = s.at<float>(0);
    const float cy = s.at<float>(1);
    const float w  = std::max(1.0f, s.at<float>(2));
    const float h  = std::max(1.0f, s.at<float>(3));
    FaceBox b;
    b.x = cx - w * 0.5f;
    b.y = cy - h * 0.5f;
    b.w = w;
    b.h = h;
    b.score = score;
    // Kalman velocity is per update-step; convert to pixels/second.
    const float inv = dtSeconds > 1e-4 ? static_cast<float>(1.0 / dtSeconds) : 0.0f;
    b.vx = s.at<float>(4) * inv;
    b.vy = s.at<float>(5) * inv;
    for (int i = 0; i < 10; ++i)
        b.lm[i] = lm[i];
    return b;
}

float iou(const FaceBox& a, const FaceBox& b)
{
    const float ax2 = a.x + a.w, ay2 = a.y + a.h;
    const float bx2 = b.x + b.w, by2 = b.y + b.h;
    const float ix1 = std::max(a.x, b.x), iy1 = std::max(a.y, b.y);
    const float ix2 = std::min(ax2, bx2), iy2 = std::min(ay2, by2);
    const float iw = std::max(0.0f, ix2 - ix1), ih = std::max(0.0f, iy2 - iy1);
    const float inter = iw * ih;
    const float uni = a.w * a.h + b.w * b.h - inter;
    return uni > 0.0f ? inter / uni : 0.0f;
}

} // namespace

FaceTracker::Track FaceTracker::makeTrack(const FaceBox& det)
{
    Track t;
    t.id = m_nextId++;
    t.hits = 1;
    t.score = det.score;
    for (int i = 0; i < 10; ++i)
        t.lm[i] = det.lm[i];
    t.hasLm = true;

    t.kf.init(8, 4, 0, CV_32F);
    cv::setIdentity(t.kf.transitionMatrix);
    t.kf.transitionMatrix.at<float>(0, 4) = 1.0f;
    t.kf.transitionMatrix.at<float>(1, 5) = 1.0f;
    t.kf.transitionMatrix.at<float>(2, 6) = 1.0f;
    t.kf.transitionMatrix.at<float>(3, 7) = 1.0f;

    t.kf.measurementMatrix = cv::Mat::zeros(4, 8, CV_32F);
    for (int i = 0; i < 4; ++i)
        t.kf.measurementMatrix.at<float>(i, i) = 1.0f;

    cv::setIdentity(t.kf.processNoiseCov, cv::Scalar::all(1e-2));
    cv::setIdentity(t.kf.measurementNoiseCov, cv::Scalar::all(3.0));
    cv::setIdentity(t.kf.errorCovPost, cv::Scalar::all(1.0));

    const float cx = det.x + det.w * 0.5f;
    const float cy = det.y + det.h * 0.5f;
    t.kf.statePost = (cv::Mat_<float>(8, 1) << cx, cy, det.w, det.h, 0, 0, 0, 0);
    t.output = det;
    return t;
}

std::vector<FaceBox> FaceTracker::update(const std::vector<FaceBox>& detections, double dtSeconds)
{
    if (dtSeconds <= 1e-4)
        dtSeconds = 1.0 / 30.0;

    // 1. Predict every track forward one step.
    for (Track& t : m_tracks) {
        const cv::Mat pred = t.kf.predict();
        t.output = boxFromState(pred, t.score, t.lm, dtSeconds);
    }

    // 2. Greedy IoU association (detection -> best unmatched track).
    std::vector<bool> trackMatched(m_tracks.size(), false);
    std::vector<bool> detMatched(detections.size(), false);

    for (size_t d = 0; d < detections.size(); ++d) {
        float bestIou = m_iouThresh;
        int   bestTrack = -1;
        for (size_t k = 0; k < m_tracks.size(); ++k) {
            if (trackMatched[k])
                continue;
            const float v = iou(detections[d], m_tracks[k].output);
            if (v >= bestIou) { bestIou = v; bestTrack = static_cast<int>(k); }
        }
        if (bestTrack >= 0) {
            Track& t = m_tracks[bestTrack];
            const FaceBox& det = detections[d];
            const float cx = det.x + det.w * 0.5f;
            const float cy = det.y + det.h * 0.5f;

            // Adaptive measurement noise: trust the detector more when the face
            // is moving fast (snappy lock), smooth more when nearly still.
            const float speed = std::hypot(t.kf.statePost.at<float>(4),
                                           t.kf.statePost.at<float>(5));
            const float r = std::clamp(5.0f - speed * 0.25f, 0.6f, 5.0f);
            cv::setIdentity(t.kf.measurementNoiseCov, cv::Scalar::all(r));

            cv::Mat meas = (cv::Mat_<float>(4, 1) << cx, cy, det.w, det.h);
            const cv::Mat corrected = t.kf.correct(meas);
            t.missed = 0;
            if (t.hits < 1000) ++t.hits;
            t.score = det.score;
            // Use the latest RAW detection landmarks (no blend): SFace alignment
            // is highly sensitive to landmark geometry, and we embed at most once
            // every few seconds — always align from the sharpest available frame.
            for (int i = 0; i < 10; ++i)
                t.lm[i] = det.lm[i];
            t.hasLm = true;
            t.output = boxFromState(corrected, t.score, t.lm, dtSeconds);
            trackMatched[bestTrack] = true;
            detMatched[d] = true;
        }
    }

    // 3. Unmatched detections -> new tracks (locked on first hit).
    for (size_t d = 0; d < detections.size(); ++d) {
        if (!detMatched[d])
            m_tracks.push_back(makeTrack(detections[d]));
    }

    // 4. Unmatched existing tracks coast; drop those missed too long.
    for (size_t k = 0; k < trackMatched.size(); ++k) {
        if (!trackMatched[k])
            m_tracks[k].missed++;
    }
    m_tracks.erase(std::remove_if(m_tracks.begin(), m_tracks.end(),
                       [this](const Track& t) { return t.missed > m_maxMissed; }),
                   m_tracks.end());

    // 5. Output every alive track (matched or bridged).
    std::vector<FaceBox> out;
    out.reserve(m_tracks.size());
    for (const Track& t : m_tracks) {
        FaceBox b = t.output;
        b.id = t.id;
        b.hits = t.hits;
        b.confirmed = t.hits >= kConfirmHits;
        out.push_back(b);
    }
    return out;
}

void FaceTracker::reset()
{
    m_tracks.clear();
    m_nextId = 1;
}

} // namespace hpb
