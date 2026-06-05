#pragma once

#include "core/FrameSource.h"
#include <opencv2/videoio.hpp>
#include <string>

namespace hpb {

/**
 * Video-file frame source. Lets the whole pipeline be exercised without a
 * webcam. Loops at end-of-stream by default so it behaves like a live feed.
 */
class VideoFileFrameSource final : public FrameSource {
public:
    explicit VideoFileFrameSource(std::string path, bool loop = true);
    ~VideoFileFrameSource() override;

    bool open() override;
    void close() override;
    bool isOpened() const override;
    bool read(cv::Mat& out) override;

    int    width()  const override { return m_width; }
    int    height() const override { return m_height; }
    double fps()    const override { return m_fps; }
    std::string name() const override { return m_name; }
    SourceKind  kind() const override { return SourceKind::File; }

private:
    std::string m_path;
    std::string m_name;
    bool   m_loop;

    int    m_width  = 0;
    int    m_height = 0;
    double m_fps    = 0.0;

    cv::VideoCapture m_cap;
};

} // namespace hpb
