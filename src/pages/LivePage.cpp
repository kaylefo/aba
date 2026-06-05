#include "pages/LivePage.h"
#include "widgets/VideoView.h"
#include "widgets/DetectionOverlay.h"
#include "core/FrameSource.h"

#include <QPushButton>
#include <QLabel>
#include <QSlider>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFrame>
#include <QEvent>
#include <QSignalBlocker>
#include <QSettings>
#include <QHash>

namespace {

QLabel* hudValue(QWidget* parent)
{
    auto* l = new QLabel(QStringLiteral("—"), parent);
    l->setObjectName("HudValue");
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return l;
}

QLabel* hudKey(const QString& text, QWidget* parent)
{
    auto* l = new QLabel(text, parent);
    l->setObjectName("HudKey");
    return l;
}

} // namespace

LivePage::LivePage(hpb::AppController* controller, QWidget* parent)
    : Page(parent)                       // chromeless hero — video is the focus
    , m_controller(controller)
{
    // --- Video surface ---
    auto* stage = new QFrame;
    stage->setObjectName("VideoStage");
    auto* stageLayout = new QVBoxLayout(stage);
    stageLayout->setContentsMargins(0, 0, 0, 0);

    m_view = new hpb::VideoView(stage);
    m_view->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    stageLayout->addWidget(m_view);
    m_view->installEventFilter(this);

    // Detection overlay (boxes + landmarks), drawn on top of the video.
    m_overlay = new hpb::DetectionOverlay(m_view);
    m_overlay->setGeometry(m_view->rect());

    // HUD overlay (child of the video view, absolutely positioned).
    m_hud = new QWidget(m_view);
    m_hud->setObjectName("Hud");
    auto* hudGrid = new QGridLayout(m_hud);
    hudGrid->setContentsMargins(14, 12, 16, 12);
    hudGrid->setHorizontalSpacing(14);
    hudGrid->setVerticalSpacing(6);
    m_hudFps   = hudValue(m_hud);
    m_hudInfer = hudValue(m_hud);
    m_hudLat   = hudValue(m_hud);
    m_hudFaces = hudValue(m_hud);
    hudGrid->addWidget(hudKey(QStringLiteral("CAPTURE"), m_hud), 0, 0);
    hudGrid->addWidget(m_hudFps,   0, 1);
    hudGrid->addWidget(hudKey(QStringLiteral("INFERENCE"), m_hud), 1, 0);
    hudGrid->addWidget(m_hudInfer, 1, 1);
    hudGrid->addWidget(hudKey(QStringLiteral("LATENCY"), m_hud), 2, 0);
    hudGrid->addWidget(m_hudLat,   2, 1);
    hudGrid->addWidget(hudKey(QStringLiteral("FACES"), m_hud), 3, 0);
    hudGrid->addWidget(m_hudFaces, 3, 1);
    hudGrid->setColumnStretch(1, 1);
    m_hud->setFixedWidth(196);
    m_hud->adjustSize();

    // "Identifying" indicator (shown when face capture is enabled).
    m_idIndicator = new QLabel(QStringLiteral("●  Identifying"), m_view);
    m_idIndicator->setObjectName("IdIndicator");
    m_idIndicator->setVisible(m_controller->captureEnabled());

    // Empty-state overlay.
    m_empty = new QWidget(m_view);
    m_empty->setObjectName("EmptyOverlay");
    auto* emptyLayout = new QVBoxLayout(m_empty);
    emptyLayout->setAlignment(Qt::AlignCenter);
    m_emptyLabel = new QLabel(m_empty);
    m_emptyLabel->setObjectName("EmptyText");
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    emptyLayout->addWidget(m_emptyLabel);

    body()->addWidget(stage, 1);

    // --- Transport bar (bottom of the hero) ---
    auto* controls = new QWidget;
    controls->setObjectName("Transport");
    auto* controlsLayout = new QHBoxLayout(controls);
    controlsLayout->setContentsMargins(16, 12, 16, 12);
    controlsLayout->setSpacing(12);

    m_startBtn = new QPushButton(QStringLiteral("Start"));
    m_startBtn->setObjectName("Primary");
    m_startBtn->setCursor(Qt::PointingHandCursor);
    m_startBtn->setMinimumWidth(120);

    // Blur strength knob (slider).
    auto* blurLabel = new QLabel(QStringLiteral("Blur"));
    blurLabel->setObjectName("FieldLabel");
    m_blurSlider = new QSlider(Qt::Horizontal);
    m_blurSlider->setObjectName("BlurSlider");
    m_blurSlider->setRange(0, 100);
    m_blurSlider->setFixedWidth(220);
    m_blurSlider->setCursor(Qt::PointingHandCursor);
    m_blurValue = new QLabel;
    m_blurValue->setObjectName("FieldLabel");
    m_blurValue->setFixedWidth(42);

    m_boxesToggle = new QPushButton(QStringLiteral("Boxes"));
    m_boxesToggle->setObjectName("Ghost");
    m_boxesToggle->setCheckable(true);
    m_boxesToggle->setChecked(true);
    m_boxesToggle->setCursor(Qt::PointingHandCursor);

    m_hudToggle = new QPushButton(QStringLiteral("HUD"));
    m_hudToggle->setObjectName("Ghost");
    m_hudToggle->setCheckable(true);
    m_hudToggle->setChecked(true);
    m_hudToggle->setCursor(Qt::PointingHandCursor);

    // Restore persisted toggle states.
    {
        QSettings s;
        m_boxesToggle->setChecked(s.value(QStringLiteral("live/boxes"), true).toBool());
        m_hudToggle->setChecked(s.value(QStringLiteral("live/hud"), true).toBool());
    }

    controlsLayout->addWidget(m_startBtn);
    controlsLayout->addSpacing(18);
    controlsLayout->addWidget(blurLabel);
    controlsLayout->addWidget(m_blurSlider);
    controlsLayout->addWidget(m_blurValue);
    controlsLayout->addStretch(1);
    controlsLayout->addWidget(m_boxesToggle);
    controlsLayout->addWidget(m_hudToggle);

    body()->addWidget(controls);

    // Warning shown if the YuNet model failed to load.
    m_detWarning = new QLabel(QStringLiteral(
        "⚠  Face model not found — detection is off. Run tools/get-model.ps1 "
        "and rebuild (the model is copied next to the exe)."));
    m_detWarning->setObjectName("FieldHint");
    m_detWarning->setWordWrap(true);
    m_detWarning->setVisible(!m_controller->detectorAvailable());
    body()->addWidget(m_detWarning);

    // --- Wiring ---
    connect(m_startBtn,    &QPushButton::clicked, this, &LivePage::onStartStop);
    connect(m_hudToggle,   &QPushButton::toggled, this, &LivePage::onHudToggled);
    connect(m_boxesToggle, &QPushButton::toggled, this, &LivePage::onBoxesToggled);
    connect(m_blurSlider, &QSlider::valueChanged, this, [this](int v) {
        m_controller->setBlurStrength(v / 100.0);
    });
    connect(m_controller, &hpb::AppController::blurParamsChanged,
            this, &LivePage::onBlurParamsChanged);

    connect(m_controller, &hpb::AppController::runningChanged,
            this, &LivePage::onRunningChanged);
    connect(m_controller, &hpb::AppController::frameReady,
            this, &LivePage::onFrame);
    connect(m_controller, &hpb::AppController::captureFpsChanged,
            this, &LivePage::onCaptureFps);
    connect(m_controller, &hpb::AppController::sourceChanged,
            this, &LivePage::onSourceChanged);
    connect(m_view, &hpb::VideoView::rendered, this, &LivePage::onRendered);
    connect(m_controller, &hpb::AppController::captureEnabledChanged, this,
            [this](bool on) { m_idIndicator->setVisible(on); layoutOverlays(); });

    m_startBtn->setEnabled(m_controller->hasSource());
    onBlurParamsChanged(m_controller->blurParams());   // seed slider + view
    updateEmptyState();
    layoutOverlays();
}

bool LivePage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_view &&
        (event->type() == QEvent::Resize || event->type() == QEvent::Show))
        layoutOverlays();
    return Page::eventFilter(watched, event);
}

void LivePage::layoutOverlays()
{
    if (!m_view)
        return;
    // Detection overlay fills the view.
    m_overlay->setGeometry(0, 0, m_view->width(), m_view->height());
    // HUD top-right with a small margin (kept above the overlay).
    m_hud->adjustSize();
    const int margin = 16;
    m_hud->move(m_view->width() - m_hud->width() - margin, margin);
    m_hud->raise();
    // Empty overlay fills the view.
    m_empty->setGeometry(0, 0, m_view->width(), m_view->height());
    m_empty->raise();
    // Identifying indicator: top-left.
    m_idIndicator->adjustSize();
    m_idIndicator->move(16, 16);
    m_idIndicator->raise();
}

void LivePage::updateEmptyState()
{
    const bool show = !m_running;
    m_empty->setVisible(show);
    m_hud->setVisible(!show && m_hudToggle->isChecked());
    if (show) {
        if (m_controller->hasSource())
            m_emptyLabel->setText(QStringLiteral("Press Start to view the live feed."));
        else
            m_emptyLabel->setText(QStringLiteral(
                "No source selected.\n\nChoose a camera in Devices, or open a video file there.\n"
                "(An iPhone needs a bridge app such as Camo, iVCam or EpocCam to appear as a camera.)"));
    }
    layoutOverlays();
}

void LivePage::onStartStop()
{
    if (m_controller->isRunning())
        m_controller->stopCapture();
    else
        m_controller->startCapture();
}

void LivePage::onRunningChanged(bool running)
{
    m_running = running;
    m_startBtn->setText(running ? QStringLiteral("Stop") : QStringLiteral("Start"));
    if (!running) {
        m_view->clearFrame();
        m_overlay->clear();
        m_hudFps->setText(QStringLiteral("—"));
        m_hudLat->setText(QStringLiteral("—"));
        m_hudInfer->setText(QStringLiteral("—"));
        m_hudFaces->setText(QStringLiteral("—"));
    }
    updateEmptyState();
}

void LivePage::onFrame(const hpb::FramePacket& packet)
{
    m_view->setFrame(packet.image, packet.captureNs, packet.faces);

    const QSize frameSize(packet.image.cols, packet.image.rows);
    QHash<int, QString> labels;
    if (m_controller->captureEnabled()) {
        for (const hpb::FaceBox& f : packet.faces) {
            const QString n = m_controller->nameForTrack(f.id);
            if (!n.isEmpty()) labels.insert(f.id, n);
        }
    }
    m_overlay->setData(packet.faces, frameSize, labels);

    m_hudFaces->setText(QString::number(packet.faces.size()));
    if (packet.inferenceMs >= 0.0)
        m_hudInfer->setText(QStringLiteral("%1 ms").arg(packet.inferenceMs, 0, 'f', 1));
    else
        m_hudInfer->setText(QStringLiteral("off"));
}

void LivePage::onCaptureFps(double fps)
{
    m_hudFps->setText(QStringLiteral("%1 fps").arg(fps, 0, 'f', 1));
}

void LivePage::onRendered(double endToEndMs, double renderMs)
{
    m_hudLat->setText(QStringLiteral("%1 ms").arg(endToEndMs, 0, 'f', 1));
    m_controller->reportRenderMetrics(endToEndMs, renderMs);
}

void LivePage::onSourceChanged(hpb::FrameSource*)
{
    m_startBtn->setEnabled(m_controller->hasSource());
    updateEmptyState();
}

void LivePage::onHudToggled(bool on)
{
    m_hud->setVisible(on && m_running);
    QSettings().setValue(QStringLiteral("live/hud"), on);
}

void LivePage::onBoxesToggled(bool on)
{
    m_overlay->setVisible(on);
    QSettings().setValue(QStringLiteral("live/boxes"), on);
}

void LivePage::onBlurParamsChanged(const hpb::BlurParams& params)
{
    m_view->setBlurParams(params);
    const int pct = int(params.strength * 100.0f + 0.5f);
    if (m_blurSlider->value() != pct) {
        QSignalBlocker block(m_blurSlider);
        m_blurSlider->setValue(pct);
    }
    m_blurValue->setText(QStringLiteral("%1%").arg(pct));
}
