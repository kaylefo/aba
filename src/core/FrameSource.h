#pragma once

#include <opencv2/core.hpp>
#include <string>

namespace hpb {

enum class SourceKind { Camera, File };

/**
 * Abstract producer of video frames. Two real implementations exist:
 * CameraFrameSource (live camera via OpenCV/Media Foundation) and
 * VideoFileFrameSource (a video file), so the whole app is testable without
 * a webcam. No fakes.
 *
 * Frames are delivered as BGR cv::Mat (CV_8UC3); the GPU upload path is added
 * in slice 3.
 */
class FrameSource {
public:
    virtual ~FrameSource() = default;

    /// Open the underlying device/file. Returns false on failure.
    virtual bool open() = 0;

    /// Release the device/file. Safe to call repeatedly.
    virtual void close() = 0;

    virtual bool isOpened() const = 0;

    /// Read the next frame into @p out. Returns false on failure or end-of-stream.
    virtual bool read(cv::Mat& out) = 0;

    virtual int    width()  const = 0;
    virtual int    height() const = 0;
    virtual double fps()    const = 0;

    virtual std::string name() const = 0;
    virtual SourceKind  kind() const = 0;
};

} // namespace hpb
