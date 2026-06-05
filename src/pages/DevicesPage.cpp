#include "pages/DevicesPage.h"

#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QFrame>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFileDialog>
#include <QStyle>
#include <QSize>
#include <QSettings>

namespace {

// A titled "card" container matching the dark theme.
QFrame* makeCard(const QString& title, QVBoxLayout** outBody)
{
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* v = new QVBoxLayout(card);
    v->setContentsMargins(22, 18, 22, 20);
    v->setSpacing(14);

    auto* t = new QLabel(title);
    t->setObjectName("CardTitle");
    v->addWidget(t);

    auto* body = new QVBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(12);
    v->addLayout(body);

    *outBody = body;
    return card;
}

QWidget* labeledRow(const QString& label, QWidget* field)
{
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(12);
    auto* l = new QLabel(label);
    l->setObjectName("FieldLabel");
    l->setFixedWidth(110);
    h->addWidget(l);
    h->addWidget(field, 1);
    return row;
}

const char* dotStateFor(hpb::AppController::Status s)
{
    using S = hpb::AppController::Status;
    switch (s) {
        case S::Connected:  return "ok";
        case S::Connecting: return "connecting";
        case S::NoSignal:   return "warn";
        case S::Error:      return "error";
        case S::Idle:       default: return "idle";
    }
}

} // namespace

DevicesPage::DevicesPage(hpb::AppController* controller, QWidget* parent)
    : Page(QStringLiteral("Devices / Input"),
           QStringLiteral("Pick a camera by friendly name, set resolution and frame rate, and see live connection status."),
           parent)
    , m_controller(controller)
{
    // --- Camera card ---
    QVBoxLayout* camBody = nullptr;
    QFrame* camCard = makeCard(QStringLiteral("Camera"), &camBody);

    m_deviceCombo = new QComboBox;
    m_deviceCombo->setObjectName("Combo");
    m_deviceCombo->setMinimumHeight(38);

    m_refreshBtn = new QPushButton(QStringLiteral("Refresh devices"));
    m_refreshBtn->setObjectName("Ghost");
    m_refreshBtn->setCursor(Qt::PointingHandCursor);

    auto* camRow = new QWidget;
    auto* camRowL = new QHBoxLayout(camRow);
    camRowL->setContentsMargins(0, 0, 0, 0);
    camRowL->setSpacing(12);
    camRowL->addWidget(m_deviceCombo, 1);
    camRowL->addWidget(m_refreshBtn);
    camBody->addWidget(camRow);

    // status indicator
    auto* statusRow = new QWidget;
    auto* statusL = new QHBoxLayout(statusRow);
    statusL->setContentsMargins(0, 4, 0, 0);
    statusL->setSpacing(10);
    m_statusDot = new QLabel;
    m_statusDot->setObjectName("StatusDot");
    m_statusDot->setProperty("state", "idle");
    m_statusText = new QLabel(QStringLiteral("Idle"));
    m_statusText->setObjectName("StatusText");
    statusL->addWidget(m_statusDot);
    statusL->addWidget(m_statusText, 1);
    camBody->addWidget(statusRow);

    m_noCamHint = new QLabel(QStringLiteral(
        "No cameras detected. A plain USB iPhone/Android shows up only as a photo "
        "device, not a camera — install a bridge app (Camo, iVCam, EpocCam or DroidCam) "
        "and it will appear here after you press Refresh devices."));
    m_noCamHint->setObjectName("FieldHint");
    m_noCamHint->setWordWrap(true);
    m_noCamHint->setVisible(false);
    camBody->addWidget(m_noCamHint);

    body()->addWidget(camCard);

    // --- Format card ---
    QVBoxLayout* fmtBody = nullptr;
    QFrame* fmtCard = makeCard(QStringLiteral("Format"), &fmtBody);

    m_resCombo = new QComboBox;
    m_resCombo->setObjectName("Combo");
    m_resCombo->setMinimumHeight(38);
    m_fpsCombo = new QComboBox;
    m_fpsCombo->setObjectName("Combo");
    m_fpsCombo->setMinimumHeight(38);

    fmtBody->addWidget(labeledRow(QStringLiteral("Resolution"), m_resCombo));
    fmtBody->addWidget(labeledRow(QStringLiteral("Target FPS"), m_fpsCombo));
    body()->addWidget(fmtCard);

    // --- Test source card ---
    QVBoxLayout* testBody = nullptr;
    QFrame* testCard = makeCard(QStringLiteral("Test source"), &testBody);

    auto* hint = new QLabel(QStringLiteral(
        "No camera? Open a video file to drive the whole pipeline without a webcam."));
    hint->setObjectName("FieldHint");
    hint->setWordWrap(true);
    testBody->addWidget(hint);

    m_fileBtn = new QPushButton(QStringLiteral("Open video file…"));
    m_fileBtn->setObjectName("Ghost");
    m_fileBtn->setCursor(Qt::PointingHandCursor);
    m_stopBtn = new QPushButton(QStringLiteral("Stop"));
    m_stopBtn->setObjectName("Ghost");
    m_stopBtn->setCursor(Qt::PointingHandCursor);

    auto* testRow = new QWidget;
    auto* testRowL = new QHBoxLayout(testRow);
    testRowL->setContentsMargins(0, 0, 0, 0);
    testRowL->setSpacing(12);
    testRowL->addWidget(m_fileBtn);
    testRowL->addWidget(m_stopBtn);
    testRowL->addStretch(1);
    testBody->addWidget(testRow);

    body()->addWidget(testCard);
    body()->addStretch(1);

    // --- Wiring ---
    connect(m_refreshBtn, &QPushButton::clicked, this, &DevicesPage::onRefresh);
    connect(m_fileBtn,    &QPushButton::clicked, this, &DevicesPage::onOpenFile);
    connect(m_stopBtn,    &QPushButton::clicked, this, &DevicesPage::onStop);
    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DevicesPage::onDeviceChanged);
    connect(m_resCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DevicesPage::onResolutionChanged);
    connect(m_fpsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &DevicesPage::onFpsChanged);

    connect(m_controller, &hpb::AppController::camerasChanged,
            this, &DevicesPage::onCamerasChanged);
    connect(m_controller, &hpb::AppController::statusChanged,
            this, &DevicesPage::onStatusChanged);

    onCamerasChanged();   // initial populate (no auto-connect)
}

void DevicesPage::onCamerasChanged()
{
    m_loading = true;
    int prevIndex = m_deviceCombo->currentData().isValid()
                        ? m_deviceCombo->currentData().toInt() : -1;
    m_deviceCombo->clear();

    const auto& cams = m_controller->cameras();
    for (const auto& cam : cams)
        m_deviceCombo->addItem(cam.friendlyName, cam.index);

    if (m_noCamHint)
        m_noCamHint->setVisible(cams.isEmpty());

    if (cams.isEmpty()) {
        m_deviceCombo->addItem(QStringLiteral("No cameras found"), -1);
        setControlsEnabled(false);
        m_loading = false;
        rebuildFormatCombos();
        return;
    }

    // Restore previous selection if still present; on first build prefer the
    // device persisted from a past session (by friendly name).
    int restore = 0;
    if (!m_restored) {
        m_restored = true;
        const QString savedName = QSettings().value(QStringLiteral("device/name")).toString();
        for (int i = 0; i < m_deviceCombo->count(); ++i) {
            if (m_deviceCombo->itemText(i) == savedName) { prevIndex = m_deviceCombo->itemData(i).toInt(); break; }
        }
    }
    for (int i = 0; i < m_deviceCombo->count(); ++i) {
        if (m_deviceCombo->itemData(i).toInt() == prevIndex) { restore = i; break; }
    }
    m_deviceCombo->setCurrentIndex(restore);
    setControlsEnabled(true);
    rebuildFormatCombos();
    m_loading = false;
}

void DevicesPage::setControlsEnabled(bool haveDevice)
{
    m_resCombo->setEnabled(haveDevice);
    m_fpsCombo->setEnabled(haveDevice);
}

void DevicesPage::rebuildFormatCombos()
{
    const bool prevLoading = m_loading;
    m_loading = true;

    m_formats.clear();
    const int devIndex = m_deviceCombo->currentData().toInt();
    QString symlink;
    for (const auto& cam : m_controller->cameras()) {
        if (cam.index == devIndex) { symlink = cam.symbolicLink; break; }
    }
    if (!symlink.isEmpty())
        m_formats = hpb::CameraEnumerator::formatsFor(symlink);

    // Fallback for devices that don't advertise native types (some virtual cams).
    if (m_formats.isEmpty()) {
        m_formats = {
            { 1920, 1080, { 60, 30 } },
            { 1280, 720,  { 60, 30 } },
            { 640,  480,  { 30 } },
        };
    }

    m_resCombo->clear();
    for (const auto& f : m_formats)
        m_resCombo->addItem(f.resolutionLabel(), QSize(f.width, f.height));

    // Default to the largest resolution that is no taller than 1080p.
    int defaultRes = 0;
    for (int i = 0; i < m_formats.size(); ++i) {
        if (m_formats[i].height <= 1080) { defaultRes = i; break; }
    }
    m_resCombo->setCurrentIndex(defaultRes);
    populateFps(defaultRes);

    m_loading = prevLoading;
}

void DevicesPage::populateFps(int resolutionIndex)
{
    m_fpsCombo->clear();
    if (resolutionIndex < 0 || resolutionIndex >= m_formats.size())
        return;
    for (int r : m_formats[resolutionIndex].frameRates)
        m_fpsCombo->addItem(QStringLiteral("%1 fps").arg(r), r);
    if (m_fpsCombo->count() > 0)
        m_fpsCombo->setCurrentIndex(0);
}

void DevicesPage::onRefresh()
{
    m_controller->refreshCameras();   // emits camerasChanged -> onCamerasChanged
}

void DevicesPage::onDeviceChanged(int)
{
    if (m_loading)
        return;
    rebuildFormatCombos();
    applySelection();
}

void DevicesPage::onResolutionChanged(int index)
{
    if (m_loading)
        return;
    m_loading = true;
    populateFps(index);
    m_loading = false;
    applySelection();
}

void DevicesPage::onFpsChanged(int)
{
    if (m_loading)
        return;
    applySelection();
}

void DevicesPage::applySelection()
{
    const int devIndex = m_deviceCombo->currentData().toInt();
    if (devIndex < 0)
        return;
    const QSize res = m_resCombo->currentData().toSize();
    const double fps = m_fpsCombo->currentData().isValid()
                           ? m_fpsCombo->currentData().toDouble() : 0.0;

    QSettings s;
    s.setValue(QStringLiteral("device/name"), m_deviceCombo->currentText());
    s.setValue(QStringLiteral("device/w"), res.width());
    s.setValue(QStringLiteral("device/h"), res.height());
    s.setValue(QStringLiteral("device/fps"), fps);

    m_controller->openCamera(devIndex, res.width(), res.height(), fps);
}

void DevicesPage::onOpenFile()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("Open video file"), QString(),
        QStringLiteral("Video files (*.mp4 *.mov *.avi *.mkv *.wmv);;All files (*.*)"));
    if (!path.isEmpty())
        m_controller->openVideoFile(path);
}

void DevicesPage::onStop()
{
    m_controller->stop();
}

void DevicesPage::onStatusChanged(hpb::AppController::Status status, const QString& message)
{
    m_statusDot->setProperty("state", dotStateFor(status));
    m_statusDot->style()->unpolish(m_statusDot);
    m_statusDot->style()->polish(m_statusDot);
    m_statusText->setText(message);
}
