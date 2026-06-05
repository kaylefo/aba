#pragma once

#include <QString>
#include <QVector>

namespace hpb {

/// One camera as seen by Media Foundation. @c index matches OpenCV CAP_MSMF.
struct CameraDevice {
    int     index = -1;
    QString friendlyName;
    QString symbolicLink;
};

/// A native capture format (resolution + the frame rates it supports).
struct CameraFormat {
    int          width  = 0;
    int          height = 0;
    QVector<int> frameRates;   // distinct integer fps, descending

    QString resolutionLabel() const {
        return QStringLiteral("%1 × %2").arg(width).arg(height);
    }
};

/**
 * Camera discovery via Windows Media Foundation. Provides friendly names
 * (e.g. "Camo Camera", "Integrated Webcam") and the real native formats a
 * device advertises, instead of cryptic indices.
 */
class CameraEnumerator {
public:
    /// All video-capture devices in MF enumeration order.
    static QVector<CameraDevice> enumerate();

    /// Native formats for the device identified by its symbolic link,
    /// sorted by resolution (largest first). Empty if none/failure.
    static QVector<CameraFormat> formatsFor(const QString& symbolicLink);
};

} // namespace hpb
