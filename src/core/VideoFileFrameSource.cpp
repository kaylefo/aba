#include "core/VideoFileFrameSource.h"

#include <filesystem>
#include <utility>

namespace hpb {

VideoFileFrameSource::VideoFileFrameSource(std::string path, bool loop)
    : m_path(std::move(path))
    , m_loop(loop)
{
    m_name = std::filesystem::path(m_path).filename().string();
}

VideoFileFrameSource::~VideoFileFrameSource()
{
    close();
}

bool VideoFileFrameSource::open()
{
    if (m_cap.isOpened())
        close();

    if (!m_cap.open(m_path))
        return false;

    m_width  = static_cast<int>(m_cap.get(cv::CAP_PROP_FRAME_WIDTH));
    m_height = static_cast<int>(m_cap.get(cv::CAP_PROP_FRAME_HEIGHT));
    m_fps    = m_cap.get(cv::CAP_PROP_FPS);
    if (m_fps <= 0.0)
        m_fps = 30.0;   // some containers report 0; assume 30
    return true;
}

void VideoFileFrameSource::close()
{
    if (m_cap.isOpened())
        m_cap.release();
}

bool VideoFileFrameSource::isOpened() const
{
    return m_cap.isOpened();
}

bool VideoFileFrameSource::read(cv::Mat& out)
{
    if (!m_cap.isOpened())
        return false;

    if (m_cap.read(out) && !out.empty())
        return true;

    // End of stream: optionally rewind and try once more.
    if (m_loop) {
        m_cap.set(cv::CAP_PROP_POS_FRAMES, 0);
        return m_cap.read(out) && !out.empty();
    }
    return false;
}

} // namespace hpb
