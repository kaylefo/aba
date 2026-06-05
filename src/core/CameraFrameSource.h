#pragma once

#include "core/FrameSource.h"
#include <opencv2/videoio.hpp>
#include <string>

namespace hpb {

/**
 * Live camera via OpenCV VideoCapture with the CAP_MSMF (Media Foundation)
 * backend, so it sees every DirectShow/MF camera including phone-bridge
 * virtual webcams (Camo, iVCam, EpocCam, ...).
 *
 * The device index matches the Media Foundation enumeration order used by
 * CameraEnumerator, so friendly names line up with the index OpenCV opens.
 */
class CameraFrameSource final : public FrameSource {
public:
    CameraFrameSource(int deviceIndex, std::string friendlyName,
                      int reqWidth = 0, int reqHeight = 0, double reqFps = 0.0);
    ~CameraFrameSource() override;

    bool open() override;
    void close() override;
    bool isOpened() const override;
    bool read(cv::Mat& out) override;

    int    width()  const override { return m_width; }
    int    height() const override { return m_height; }
    double fps()    const override { return m_fps; }
    std::string name() const override { return m_name; }
    SourceKind  kind() const override { return SourceKind::Camera; }

private:
    int    m_index;
    std::string m_name;
    int    m_reqWidth;
    int    m_reqHeight;
    double m_reqFps;

    int    m_width  = 0;
    int    m_height = 0;
    double m_fps    = 0.0;

    cv::VideoCapture m_cap;
};

} // namespace hpb
