#include "core/CameraFrameSource.h"

#include <utility>

namespace hpb {

CameraFrameSource::CameraFrameSource(int deviceIndex, std::string friendlyName,
                                     int reqWidth, int reqHeight, double reqFps)
    : m_index(deviceIndex)
    , m_name(std::move(friendlyName))
    , m_reqWidth(reqWidth)
    , m_reqHeight(reqHeight)
    , m_reqFps(reqFps)
{
}

CameraFrameSource::~CameraFrameSource()
{
    close();
}

bool CameraFrameSource::open()
{
    if (m_cap.isOpened())
        close();

    // Media Foundation backend: enumerates MF + DirectShow virtual cameras.
    if (!m_cap.open(m_index, cv::CAP_MSMF))
        return false;

    // Prefer MJPG so 720p/1080p can run at full frame rate over USB.
    m_cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));

    if (m_reqWidth > 0 && m_reqHeight > 0) {
        m_cap.set(cv::CAP_PROP_FRAME_WIDTH,  m_reqWidth);
        m_cap.set(cv::CAP_PROP_FRAME_HEIGHT, m_reqHeight);
    }
    if (m_reqFps > 0.0)
        m_cap.set(cv::CAP_PROP_FPS, m_reqFps);

    // Keep capture latency low: ask the backend for a 1-frame buffer.
    m_cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

    m_width  = static_cast<int>(m_cap.get(cv::CAP_PROP_FRAME_WIDTH));
    m_height = static_cast<int>(m_cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    m_fps    = m_cap.get(cv::CAP_PROP_FPS);

    return true;
}

void CameraFrameSource::close()
{
    if (m_cap.isOpened())
        m_cap.release();
}

bool CameraFrameSource::isOpened() const
{
    return m_cap.isOpened();
}

bool CameraFrameSource::read(cv::Mat& out)
{
    if (!m_cap.isOpened())
        return false;
    return m_cap.read(out) && !out.empty();
}

} // namespace hpb
