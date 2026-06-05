#include "app/MainWindow.h"
#include "app/SideBar.h"
#include "app/AppController.h"
#include "widgets/Toast.h"

#include "pages/LivePage.h"
#include "pages/DevicesPage.h"
#include "pages/BlurPage.h"
#include "pages/PerformancePage.h"
#include "pages/PeoplePage.h"
#include "pages/AboutPage.h"

#include <QStackedWidget>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QWidget>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>

namespace {
constexpr int kDrawerWidth = 376;

// Rail order → which center page and which drawer panel to show.
// centerPage: 0 = Live hero, 1 = People gallery.
// drawerPanel: -1 = collapse drawer, else index into the drawer stack.
struct NavMap { int centerPage; int drawerPanel; };
const NavMap kNav[] = {
    { 0, -1 },  // 0 Live        → hero, drawer hidden
    { 0,  0 },  // 1 Devices     → hero, drawer: Devices
    { 0,  1 },  // 2 Blur        → hero, drawer: Blur
    { 1, -1 },  // 3 People      → gallery, drawer hidden
    { 0,  2 },  // 4 Performance → hero, drawer: Performance
    { 0,  3 },  // 5 About       → hero, drawer: About
};
} // namespace

MainWindow::MainWindow(QWidget* parent)
    : FramelessWindow(parent)
{
    setWindowTitle(QStringLiteral("HPB - Hairy Palantir Balls"));

    m_controller = new hpb::AppController(this);

    auto* content = new QWidget(this);
    content->setObjectName("ContentRoot");
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // --- Left icon rail ---
    m_rail = new SideBar(content);

    // --- Center: persistent live hero + full People gallery ---
    m_centerStack = new QStackedWidget(content);
    m_centerStack->setObjectName("CenterStage");
    m_centerStack->addWidget(new LivePage(m_controller, m_centerStack));    // 0
    m_centerStack->addWidget(new PeoplePage(m_controller, m_centerStack));  // 1

    // --- Right collapsible drawer ---
    m_drawer = new QWidget(content);
    m_drawer->setObjectName("Drawer");
    auto* drawerLayout = new QVBoxLayout(m_drawer);
    drawerLayout->setContentsMargins(0, 0, 0, 0);
    drawerLayout->setSpacing(0);
    m_drawerStack = new QStackedWidget(m_drawer);
    m_drawerStack->setMinimumWidth(kDrawerWidth);
    m_drawerStack->addWidget(new DevicesPage(m_controller, m_drawerStack));     // 0
    m_drawerStack->addWidget(new BlurPage(m_controller, m_drawerStack));        // 1
    m_drawerStack->addWidget(new PerformancePage(m_controller, m_drawerStack)); // 2
    m_drawerStack->addWidget(new AboutPage(m_drawerStack));                     // 3
    drawerLayout->addWidget(m_drawerStack);
    m_drawer->setMaximumWidth(0);   // start collapsed (Live)

    m_drawerAnim = new QPropertyAnimation(m_drawer, "maximumWidth", this);
    m_drawerAnim->setDuration(190);
    m_drawerAnim->setEasingCurve(QEasingCurve::OutCubic);

    // Rail entries (Segoe MDL2 Assets glyphs), in display order.
    struct Entry { const char* label; QChar glyph; };
    const Entry entries[] = {
        { "Live",        QChar(0xE714) },
        { "Devices",     QChar(0xE7F8) },
        { "Blur",        QChar(0xE790) },
        { "People",      QChar(0xE716) },
        { "Performance", QChar(0xE9D9) },
        { "About",       QChar(0xE946) },
    };
    for (const auto& e : entries)
        m_rail->addEntry(QString::fromUtf8(e.label), e.glyph);

    layout->addWidget(m_rail);
    layout->addWidget(m_centerStack, 1);
    layout->addWidget(m_drawer);

    connect(m_rail, &SideBar::currentChanged, this, &MainWindow::onNavChanged);

    setContentWidget(content);

    // Transient error notifications.
    m_toast = new hpb::Toast(this);
    connect(m_controller, &hpb::AppController::statusChanged, this,
            [this](hpb::AppController::Status s, const QString& msg) {
                using S = hpb::AppController::Status;
                if (s == S::Error)
                    m_toast->showMessage(msg, hpb::Toast::Level::Error);
                else if (s == S::NoSignal)
                    m_toast->showMessage(msg, hpb::Toast::Level::Warning);
            });
    if (!m_controller->detectorAvailable())
        m_toast->showMessage(QStringLiteral("Face model not found — detection is off."),
                             hpb::Toast::Level::Warning, 5000);

    m_rail->setCurrentIndex(0);
}

void MainWindow::onNavChanged(int railIndex)
{
    if (railIndex < 0 || railIndex >= int(sizeof(kNav) / sizeof(kNav[0])))
        return;
    const NavMap nav = kNav[railIndex];

    // Center crossfade between hero and gallery.
    if (m_centerStack->currentIndex() != nav.centerPage) {
        m_centerStack->setCurrentIndex(nav.centerPage);
        QWidget* page = m_centerStack->currentWidget();
        if (page) {
            auto* fx = new QGraphicsOpacityEffect(page);
            page->setGraphicsEffect(fx);
            auto* anim = new QPropertyAnimation(fx, "opacity", this);
            anim->setDuration(160);
            anim->setStartValue(0.0);
            anim->setEndValue(1.0);
            anim->setEasingCurve(QEasingCurve::OutCubic);
            connect(anim, &QPropertyAnimation::finished, page,
                    [page] { page->setGraphicsEffect(nullptr); });
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        }
    }

    if (nav.drawerPanel >= 0)
        m_drawerStack->setCurrentIndex(nav.drawerPanel);
    setDrawerOpen(nav.drawerPanel >= 0);
}

void MainWindow::setDrawerOpen(bool open)
{
    const int target = open ? kDrawerWidth : 0;
    if (m_drawer->maximumWidth() == target)
        return;
    m_drawerAnim->stop();
    m_drawerAnim->setStartValue(m_drawer->maximumWidth());
    m_drawerAnim->setEndValue(target);
    m_drawerAnim->start();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    FramelessWindow::resizeEvent(event);
    if (m_toast)
        m_toast->reposition();
}

void MainWindow::playFile(const QString& path)
{
    m_rail->setCurrentIndex(0);          // LIVE hero
    m_controller->openVideoFile(path);
    m_controller->startCapture();
}

void MainWindow::enableMetrics(const QString& csvPath)
{
    m_controller->enableMetricsLog(csvPath);
}
