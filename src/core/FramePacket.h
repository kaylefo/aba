#pragma once

#include "core/Detection.h"

#include <opencv2/core.hpp>
#include <QVector>
#include <QMetaType>
#include <cstdint>

namespace hpb {

/**
 * One processed frame travelling from the capture/inference stage to the UI:
 * the image plus any detected faces and the time inference took. This is the
 * unit passed through the bounded pipeline queues in slice 6.
 */
struct FramePacket {
    cv::Mat          image;              // BGR, continuous
    std::int64_t     captureNs = 0;      // steady-clock capture time
    QVector<FaceBox> faces;
    double           inferenceMs = -1.0; // <0 means no detector ran
};

} // namespace hpb

Q_DECLARE_METATYPE(hpb::FramePacket)
