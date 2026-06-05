#include "widgets/VideoView.h"
#include "core/Clock.h"

#include <QOpenGLFramebufferObject>
#include <QElapsedTimer>
#include <QMutexLocker>
#include <QVector2D>
#include <QVector4D>
#include <cmath>
#include <algorithm>

namespace hpb {

namespace {

constexpr int kMaxFaces  = 32;
constexpr int kBlurScale = 4;     // blur runs at 1/4 resolution (fast + smooth)

// ---- Composite (final) shaders -------------------------------------------
const char* kCompositeVert = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTex;
out vec2 vTex;
uniform vec2 uScale;
void main() { vTex = aTex; gl_Position = vec4(aPos * uScale, 0.0, 1.0); }
)";

const char* kCompositeFrag = R"(
#version 330 core
in vec2 vTex;
out vec4 fragColor;
uniform sampler2D uSource;
uniform sampler2D uBlur;
uniform int   uMode;       // 0 = gaussian (use uBlur), 1 = pixelate
uniform int   uShape;      // 0 = ellipse, 1 = rounded box
uniform float uFeather;    // 0..1
uniform vec2  uBlocks;     // pixelate block grid
uniform int   uFaceCount;
uniform vec4  uFaces[32];  // cx, cy, halfX, halfY  (image-uv units, padded)

float sdRoundRect(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

// Quintic smootherstep (C2-continuous) — eliminates the faint banding the cubic
// smoothstep leaves in the feather falloff, especially on the downscaled blur.
float smoother(float e0, float e1, float x) {
    float t = clamp((x - e0) / max(e1 - e0, 1e-5), 0.0, 1.0);
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

void main() {
    vec3 src = texture(uSource, vTex).rgb;
    float m = 0.0;
    for (int i = 0; i < 32; ++i) {
        if (i >= uFaceCount) break;
        vec4 f = uFaces[i];
        vec2 c = f.xy;
        vec2 hr = max(f.zw, vec2(1e-4));
        float mi;
        if (uShape == 0) {
            float r = length((vTex - c) / hr);
            mi = 1.0 - smoother(1.0 - uFeather, 1.0, r);
        } else {
            float corner = min(hr.x, hr.y) * 0.35;
            float sd = sdRoundRect(vTex - c, hr, corner);
            float fw = max(uFeather * min(hr.x, hr.y), 1e-4);
            mi = 1.0 - smoother(0.0, fw, sd);
        }
        m = max(m, mi);
    }
    vec3 eff;
    if (uMode == 0) {
        eff = texture(uBlur, vTex).rgb;
    } else {
        vec2 b = (floor(vTex * uBlocks) + 0.5) / uBlocks;
        eff = texture(uSource, b).rgb;
    }
    vec3 outc = mix(src, eff, clamp(m, 0.0, 1.0));
    fragColor = vec4(outc.bgr, 1.0);   // BGR upload -> RGB out
}
)";

// ---- Separable Gaussian blur shaders -------------------------------------
const char* kBlurVert = R"(
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTex;
out vec2 vTex;
void main() { vTex = aTex; gl_Position = vec4(aPos, 0.0, 1.0); }
)";

const char* kBlurFrag = R"(
#version 330 core
in vec2 vTex;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2  uDir;     // texel step in blur direction
uniform float uSigma;
uniform int   uRadius;
// Linear-sampling Gaussian: each bilinear tap covers a pair of texels, so this
// needs ~half the texture fetches of a naive per-texel kernel for the same blur.
void main() {
    if (uRadius <= 0) { fragColor = texture(uTex, vTex); return; }
    float s2 = 2.0 * uSigma * uSigma;
    vec3 acc = texture(uTex, vTex).rgb;     // center, weight 1
    float wsum = 1.0;
    for (int i = 1; i <= 24; i += 2) {
        if (i > uRadius) break;
        float w1 = exp(-float(i * i) / s2);
        float w2 = (i + 1 <= uRadius) ? exp(-float((i + 1) * (i + 1)) / s2) : 0.0;
        float w = w1 + w2;
        float off = (w > 0.0) ? (float(i) * w1 + float(i + 1) * w2) / w : float(i);
        acc += texture(uTex, vTex + uDir * off).rgb * w;
        acc += texture(uTex, vTex - uDir * off).rgb * w;
        wsum += 2.0 * w;
    }
    fragColor = vec4(acc / wsum, 1.0);
}
)";

const float kQuadFlip[] = {   // composite: pos.y=+1 -> tex v=0 (image upright)
    -1.f, -1.f, 0.f, 1.f,
     1.f, -1.f, 1.f, 1.f,
    -1.f,  1.f, 0.f, 0.f,
     1.f,  1.f, 1.f, 0.f,
};
const float kQuadPlain[] = {  // blur FBO passes: pos.y=-1 -> tex v=0
    -1.f, -1.f, 0.f, 0.f,
     1.f, -1.f, 1.f, 0.f,
    -1.f,  1.f, 0.f, 1.f,
     1.f,  1.f, 1.f, 1.f,
};

void setupQuad(QOpenGLShaderProgram& prog, QOpenGLVertexArrayObject& vao,
               QOpenGLBuffer& vbo, const float* data, int bytes)
{
    vao.create();
    vao.bind();
    vbo.create();
    vbo.bind();
    vbo.allocate(data, bytes);
    prog.enableAttributeArray(0);
    prog.setAttributeBuffer(0, GL_FLOAT, 0, 2, 4 * sizeof(float));
    prog.enableAttributeArray(1);
    prog.setAttributeBuffer(1, GL_FLOAT, 2 * sizeof(float), 2, 4 * sizeof(float));
    vbo.release();
    vao.release();
}

} // namespace

VideoView::VideoView(QWidget* parent)
    : QOpenGLWidget(parent)
{
    setMinimumHeight(320);
    // Continuously repaint so predict-to-present updates every refresh (vsync
    // throttles the actual present). The texture is re-uploaded only on new frames.
    connect(&m_repaintTimer, &QTimer::timeout, this, [this] {
        if (m_hasFrame) update();
    });
    m_repaintTimer.setInterval(8);   // ~125 Hz ceiling; vsync caps to the monitor
    // Started only while a frame is present (see setFrame/clearFrame) to avoid
    // burning GPU/power when idle or off the Live page.
}

VideoView::~VideoView()
{
    makeCurrent();
    if (m_texture)
        glDeleteTextures(1, &m_texture);
    m_fboA.reset();
    m_fboB.reset();
    m_vboFlip.destroy();
    m_vboQuad.destroy();
    m_vaoFlip.destroy();
    m_vaoQuad.destroy();
    doneCurrent();
}

void VideoView::initializeGL()
{
    initializeOpenGLFunctions();
    glClearColor(0.047f, 0.051f, 0.067f, 1.0f);

    m_composite.addShaderFromSourceCode(QOpenGLShader::Vertex, kCompositeVert);
    m_composite.addShaderFromSourceCode(QOpenGLShader::Fragment, kCompositeFrag);
    m_composite.link();

    m_blur.addShaderFromSourceCode(QOpenGLShader::Vertex, kBlurVert);
    m_blur.addShaderFromSourceCode(QOpenGLShader::Fragment, kBlurFrag);
    m_blur.link();

    setupQuad(m_composite, m_vaoFlip, m_vboFlip, kQuadFlip, sizeof(kQuadFlip));
    setupQuad(m_blur,      m_vaoQuad, m_vboQuad, kQuadPlain, sizeof(kQuadPlain));

    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void VideoView::resizeGL(int w, int h)
{
    m_viewW = w;
    m_viewH = h;
}

void VideoView::ensureBlurTargets(int frameW, int frameH)
{
    const int bw = std::max(1, frameW / kBlurScale);
    const int bh = std::max(1, frameH / kBlurScale);
    if (m_fboA && m_blurW == bw && m_blurH == bh)
        return;

    m_fboA = std::make_unique<QOpenGLFramebufferObject>(bw, bh);
    m_fboB = std::make_unique<QOpenGLFramebufferObject>(bw, bh);
    m_blurW = bw;
    m_blurH = bh;

    for (auto* fbo : {m_fboA.get(), m_fboB.get()}) {
        glBindTexture(GL_TEXTURE_2D, fbo->texture());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void VideoView::setFrame(const cv::Mat& frame, qint64 captureNs, const QVector<FaceBox>& faces)
{
    if (frame.empty())
        return;
    QMutexLocker lock(&m_mutex);
    if (frame.isContinuous() && frame.type() == CV_8UC3)
        m_pending = frame;
    else
        m_pending = frame.clone();
    m_pendingNs = captureNs;
    m_faces = faces;
    m_hasFrame = true;
    m_frameDirty = true;
    lock.unlock();
    if (!m_repaintTimer.isActive())
        m_repaintTimer.start();
    update();
}

void VideoView::setBlurParams(const BlurParams& params)
{
    {
        QMutexLocker lock(&m_mutex);
        m_params = params;
    }
    update();
}

void VideoView::clearFrame()
{
    m_repaintTimer.stop();
    QMutexLocker lock(&m_mutex);
    m_hasFrame = false;
    m_pending.release();
    m_faces.clear();
    lock.unlock();
    update();
}

void VideoView::paintGL()
{
    const GLuint defaultFbo = defaultFramebufferObject();
    glBindFramebuffer(GL_FRAMEBUFFER, defaultFbo);
    glViewport(0, 0, m_viewW, m_viewH);
    glClear(GL_COLOR_BUFFER_BIT);

    cv::Mat frame;
    qint64 captureNs = 0;
    QVector<FaceBox> faces;
    BlurParams params;
    bool dirty = false;
    {
        QMutexLocker lock(&m_mutex);
        if (!m_hasFrame)
            return;
        frame = m_pending;
        captureNs = m_pendingNs;
        faces = m_faces;
        params = m_params;
        dirty = m_frameDirty;
        m_frameDirty = false;
    }
    if (frame.empty())
        return;

    QElapsedTimer paintTimer;
    paintTimer.start();

    // Upload the source frame only when it actually changed (interpolation
    // repaints reuse the texture and just recompute predicted face positions).
    glBindTexture(GL_TEXTURE_2D, m_texture);
    if (dirty || frame.cols != m_texW || frame.rows != m_texH) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        if (frame.cols != m_texW || frame.rows != m_texH) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, frame.cols, frame.rows, 0,
                         GL_RGB, GL_UNSIGNED_BYTE, frame.data);
            m_texW = frame.cols;
            m_texH = frame.rows;
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.cols, frame.rows,
                            GL_RGB, GL_UNSIGNED_BYTE, frame.data);
        }
    }

    // Build the face list (largest-first; optionally only the largest).
    std::vector<FaceBox> use(faces.begin(), faces.end());
    std::sort(use.begin(), use.end(),
              [](const FaceBox& a, const FaceBox& b) { return a.area() > b.area(); });
    if (!params.blurAllFaces && use.size() > 1)
        use.resize(1);
    if (static_cast<int>(use.size()) > kMaxFaces)
        use.resize(kMaxFaces);

    const bool wantBlur = params.enabled && !use.empty() && params.strength > 0.001f;

    // Gaussian parameters (in blur-FBO texels).
    const float sigma  = params.strength * 6.0f;
    const int   radius = wantBlur ? std::min(24, int(std::ceil(sigma * 3.0f))) : 0;
    const bool  gaussian = (params.style == BlurStyle::Gaussian);

    GLuint blurTex = m_texture;   // fallback: source (no visible blur)

    if (wantBlur && gaussian && radius > 0) {
        ensureBlurTargets(frame.cols, frame.rows);

        m_blur.bind();
        m_blur.setUniformValue("uSigma", sigma);
        m_blur.setUniformValue("uRadius", radius);
        glActiveTexture(GL_TEXTURE0);
        m_blur.setUniformValue("uTex", 0);

        // Horizontal pass: source -> fboA
        m_fboA->bind();
        glViewport(0, 0, m_blurW, m_blurH);
        glBindTexture(GL_TEXTURE_2D, m_texture);
        m_blur.setUniformValue("uDir", QVector2D(1.0f / m_blurW, 0.0f));
        m_vaoQuad.bind();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        m_vaoQuad.release();

        // Vertical pass: fboA -> fboB
        m_fboB->bind();
        glBindTexture(GL_TEXTURE_2D, m_fboA->texture());
        m_blur.setUniformValue("uDir", QVector2D(0.0f, 1.0f / m_blurH));
        m_vaoQuad.bind();
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        m_vaoQuad.release();

        m_blur.release();
        blurTex = m_fboB->texture();
    }

    // Composite to screen.
    glBindFramebuffer(GL_FRAMEBUFFER, defaultFbo);
    glViewport(0, 0, m_viewW, m_viewH);

    const float widgetAspect = float(width()) / float(qMax(1, height()));
    const float frameAspect  = float(frame.cols) / float(qMax(1, frame.rows));
    float sx = 1.0f, sy = 1.0f;
    if (frameAspect > widgetAspect)
        sy = widgetAspect / frameAspect;
    else
        sx = frameAspect / widgetAspect;

    m_composite.bind();
    m_composite.setUniformValue("uScale", QVector2D(sx, sy));
    m_composite.setUniformValue("uMode", (wantBlur && !gaussian) ? 1 : 0);
    m_composite.setUniformValue("uShape", params.shape == MaskShape::Ellipse ? 0 : 1);
    m_composite.setUniformValue("uFeather", std::clamp(params.feather, 0.02f, 0.95f));

    // Pixelate block grid from strength.
    const float blockPx = 1.0f + params.strength * 55.0f;
    m_composite.setUniformValue("uBlocks",
        QVector2D(std::max(1.0f, frame.cols / blockPx),
                  std::max(1.0f, frame.rows / blockPx)));

    // Predict-to-present: advance each face by its velocity over the MEASURED
    // capture→present latency (rolling EWMA of end-to-end ms + one vsync margin) so
    // the mask LEADS the motion exactly on any GPU. Clamped so noise can't fling it.
    const double lead = std::clamp(m_latencyEwmaMs / 1000.0 + 0.004, 0.0, 0.06);

    const int faceCount = wantBlur ? static_cast<int>(use.size()) : 0;
    m_composite.setUniformValue("uFaceCount", faceCount);
    for (int i = 0; i < faceCount; ++i) {
        const FaceBox& f = use[i];
        const float predX = f.vx * float(lead);
        const float predY = f.vy * float(lead);
        const float cx = (f.x + f.w * 0.5f + predX) / frame.cols;
        const float cy = (f.y + f.h * 0.5f + predY) / frame.rows;
        // Grow the ROI a touch in the motion direction so fast moves stay covered.
        const float speed = std::hypot(f.vx, f.vy);                 // px/s
        const float velPad = std::clamp(speed * float(lead) /
                                        std::max(f.w, f.h), 0.0f, 0.40f);
        const float pad = 1.0f + params.roiPadding + velPad;
        const float hx = (f.w * 0.5f * pad) / frame.cols;
        const float hy = (f.h * 0.5f * pad) / frame.rows;
        m_composite.setUniformValue(
            m_composite.uniformLocation(QStringLiteral("uFaces[%1]").arg(i)),
            QVector4D(cx, cy, hx, hy));
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    m_composite.setUniformValue("uSource", 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blurTex);
    m_composite.setUniformValue("uBlur", 1);

    m_vaoFlip.bind();
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    m_vaoFlip.release();
    m_composite.release();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);

    const double renderMs = paintTimer.nsecsElapsed() / 1.0e6;
    const double endToEnd = (steadyNowNs() - captureNs) / 1.0e6;
    // Rolling EWMA of capture→present latency feeds next frame's predict lead.
    if (endToEnd > 0.0 && endToEnd < 200.0)
        m_latencyEwmaMs = 0.9 * m_latencyEwmaMs + 0.1 * endToEnd;
    emit rendered(endToEnd, renderMs);
}

} // namespace hpb
