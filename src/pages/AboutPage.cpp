#include "pages/AboutPage.h"

#include <QFrame>
#include <QLabel>
#include <QVBoxLayout>
#include <QCoreApplication>

AboutPage::AboutPage(QWidget* parent)
    : Page(QStringLiteral("About"),
           QStringLiteral("Application information."),
           parent)
{
    auto* card = new QFrame;
    card->setObjectName("PlaceholderCard");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(32, 30, 32, 30);
    layout->setSpacing(4);

    auto* mark = new QLabel(QStringLiteral("HPB"), card);
    mark->setObjectName("AboutMark");
    mark->setAlignment(Qt::AlignHCenter);

    auto* tagline = new QLabel(QStringLiteral("Hairy Palantir Balls"), card);
    tagline->setObjectName("AboutTagline");
    tagline->setAlignment(Qt::AlignHCenter);

    auto* version = new QLabel(
        QStringLiteral("Version %1   ·   built %2")
            .arg(QCoreApplication::applicationVersion(), QStringLiteral(__DATE__)),
        card);
    version->setObjectName("AboutVersion");
    version->setAlignment(Qt::AlignHCenter);

    auto* desc = new QLabel(
        QStringLiteral(
            "A privacy camera for Windows. It takes a live camera feed, detects and "
            "tracks every face in real time, and blurs faces on the GPU with near-zero "
            "perceived latency. Connect a phone over USB-C (via Camo, iVCam, EpocCam, "
            "and similar), pick it from the dropdown, and the blurred result appears live."),
        card);
    desc->setObjectName("AboutDescription");
    desc->setWordWrap(true);
    desc->setAlignment(Qt::AlignHCenter);

    auto* stack = new QLabel(
        QStringLiteral(
            "Qt 6 (frameless UI + QOpenGLWidget GPU video) · OpenCV (MSMF capture) · "
            "YuNet detection · SFace re-ID · ONNX Runtime + DirectML (GPU) · per-face Kalman "
            "tracking · separable-Gaussian / pixelate GPU blur"),
        card);
    stack->setObjectName("AboutDescription");
    stack->setWordWrap(true);
    stack->setAlignment(Qt::AlignHCenter);

    auto* perf = new QLabel(
        QStringLiteral(
            "3-stage threaded pipeline with drop-oldest queues + predict-to-present "
            "tracking. Typical end-to-end latency ~20 ms (well under the 30 ms target)."),
        card);
    perf->setObjectName("AboutVersion");
    perf->setWordWrap(true);
    perf->setAlignment(Qt::AlignHCenter);

    auto* privacy = new QLabel(
        QStringLiteral(
            "Privacy: face capture is opt-in and off by default. When enabled, captured "
            "photos auto-delete after 30 days. All data stays on this device."),
        card);
    privacy->setObjectName("AboutVersion");
    privacy->setWordWrap(true);
    privacy->setAlignment(Qt::AlignHCenter);

    auto* links = new QLabel(
        QStringLiteral(
            "<a href=\"https://opencv.org\">OpenCV</a> &nbsp;·&nbsp; "
            "<a href=\"https://www.qt.io\">Qt 6</a> &nbsp;·&nbsp; "
            "<a href=\"https://onnxruntime.ai\">ONNX Runtime</a> &nbsp;·&nbsp; "
            "<a href=\"https://github.com/opencv/opencv_zoo\">OpenCV Zoo models</a>"),
        card);
    links->setObjectName("AboutLinks");
    links->setAlignment(Qt::AlignHCenter);
    links->setOpenExternalLinks(true);
    links->setTextInteractionFlags(Qt::TextBrowserInteraction);

    layout->addWidget(mark);
    layout->addWidget(tagline);
    layout->addSpacing(8);
    layout->addWidget(version);
    layout->addSpacing(16);
    layout->addWidget(desc);
    layout->addSpacing(14);
    layout->addWidget(stack);
    layout->addSpacing(14);
    layout->addWidget(perf);
    layout->addSpacing(10);
    layout->addWidget(privacy);
    layout->addSpacing(18);
    layout->addWidget(links);

    body()->addWidget(card);
    body()->addStretch(1);
}
