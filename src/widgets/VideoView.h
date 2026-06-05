#pragma once

#include <QOpenGLWidget>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLBuffer>
#include <QOpenGLVertexArrayObject>
#include <QMutex>
#include <QTimer>
#include <memory>
#include <opencv2/core.hpp>

#include "core/Detection.h"
#include "core/BlurParams.h"

class QOpenGLFramebufferObject;

namespace hpb {

/**
 * GPU video display + face blur. The frame is uploaded once to a texture; faces
 * are blurred entirely on the GPU:
 *   - Gaussian: two separable 1D blur passes into a downscaled ping-pong FBO,
 *     then a composite pass that blends source vs blurred through a feathered
 *     ellipse / rounded-box mask (one per face).
 *   - Pixelate: the composite pass samples the source at quantized block
 *     coordinates inside the same mask.
 * The display path never reads back from the GPU (no per-frame round-trip).
 */
class VideoView : public QOpenGLWidget, protected QOpenGLFunctions {
    Q_OBJECT
public:
    explicit VideoView(QWidget* parent = nullptr);
    ~VideoView() override;

public slots:
    void setFrame(const cv::Mat& frame, qint64 captureNs, const QVector<FaceBox>& faces);
    void setBlurParams(const BlurParams& params);
    void clearFrame();

signals:
    void rendered(double endToEndMs, double renderMs);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

private:
    void ensureBlurTargets(int frameW, int frameH);

    QOpenGLShaderProgram     m_composite;
    QOpenGLShaderProgram     m_blur;
    QOpenGLVertexArrayObject m_vaoFlip;     // composite (screen, V-flipped)
    QOpenGLBuffer            m_vboFlip{QOpenGLBuffer::VertexBuffer};
    QOpenGLVertexArrayObject m_vaoQuad;     // blur passes (FBO, no flip)
    QOpenGLBuffer            m_vboQuad{QOpenGLBuffer::VertexBuffer};

    GLuint m_texture = 0;
    int    m_texW = 0;
    int    m_texH = 0;

    std::unique_ptr<QOpenGLFramebufferObject> m_fboA;
    std::unique_ptr<QOpenGLFramebufferObject> m_fboB;
    int m_blurW = 0;
    int m_blurH = 0;

    int m_viewW = 1;
    int m_viewH = 1;

    QMutex   m_mutex;
    cv::Mat  m_pending;
    qint64   m_pendingNs = 0;
    QVector<FaceBox> m_faces;
    bool     m_hasFrame = false;
    bool     m_frameDirty = false;     // new frame to upload?

    QTimer   m_repaintTimer;           // drives continuous predict-to-present repaint
    BlurParams m_params;

    // Rolling average of measured end-to-end latency (ms), used as the exact
    // predict-to-present lead instead of a hard-coded constant — correct on any GPU.
    double m_latencyEwmaMs = 18.0;
};

} // namespace hpb
