#pragma once

namespace hpb {

/**
 * One detected face in source-frame pixel coordinates.
 * Landmarks (YuNet order): right eye, left eye, nose tip, right mouth corner,
 * left mouth corner — stored as 5 (x, y) pairs in lm[10].
 */
struct FaceBox {
    int   id = -1;          // stable track id (from FaceTracker); -1 = raw detection
    int   hits = 0;         // consecutive detections backing this track (1 = brand new)
    bool  confirmed = false;// hits >= confirmation threshold — eligible for identity enrollment
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    float score = 0.0f;
    float lm[10] = {0};
    // Center velocity in pixels/second (from the Kalman state), used to
    // predict the face position forward to display time ("lock-on").
    float vx = 0.0f;
    float vy = 0.0f;

    float area() const { return w * h; }
};

} // namespace hpb
