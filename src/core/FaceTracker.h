#pragma once

#include "core/Detection.h"

#include <opencv2/video/tracking.hpp>
#include <vector>

namespace hpb {

/**
 * Per-face Kalman smoothing + short-term bridging.
 *
 * Detections are associated to existing tracks by IoU. Matched tracks are
 * corrected (the smoothed box removes jitter); unmatched tracks coast on the
 * Kalman prediction for up to a few frames so the blur never flickers off on a
 * single missed detection. (cv::TrackerKCF lives in opencv_contrib, which the
 * prebuilt OpenCV build omits — Kalman prediction provides the bridge instead.)
 */
class FaceTracker {
public:
    /// Feed this frame's raw detections (and the seconds since the previous
    /// update) and get back the smoothed/bridged faces. Output boxes carry a
    /// per-second center velocity so the renderer can predict to display time.
    std::vector<FaceBox> update(const std::vector<FaceBox>& detections, double dtSeconds);
    void reset();

private:
    struct Track {
        int             id = 0;
        cv::KalmanFilter kf;
        int             missed = 0;
        int             hits = 0;   // consecutive detections (confirmation count)
        float           score = 0.0f;
        float           lm[10] = {0};
        bool            hasLm = false;
        FaceBox         output;   // latest smoothed/predicted box
    };

    Track makeTrack(const FaceBox& det);

    std::vector<Track> m_tracks;
    int   m_nextId    = 1;
    int   m_maxMissed = 15;      // bridge brief occlusions, but drop ghosts quickly
    float m_iouThresh = 0.30f;   // stricter spatial match → fewer ID swaps in crowds

    static constexpr int kConfirmHits = 2;  // hits before a track is "confirmed" for enrollment
};

} // namespace hpb
