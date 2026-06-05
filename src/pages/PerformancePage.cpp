#include "pages/PerformancePage.h"

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QButtonGroup>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QTimer>

namespace {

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
    body->setSpacing(10);
    v->addLayout(body);
    *outBody = body;
    return card;
}

QLabel* metricRow(QGridLayout* g, int row, const QString& key)
{
    auto* k = new QLabel(key);
    k->setObjectName("FieldLabel");
    auto* v = new QLabel(QStringLiteral("—"));
    v->setObjectName("MetricValue");
    v->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    g->addWidget(k, row, 0);
    g->addWidget(v, row, 1);
    return v;
}

} // namespace

PerformancePage::PerformancePage(hpb::AppController* controller, QWidget* parent)
    : Page(QStringLiteral("Performance"),
           QStringLiteral("Live pipeline metrics and the GPU backend selector."),
           parent)
    , m_controller(controller)
{
    // --- Backend card ---
    QVBoxLayout* backendBody = nullptr;
    body()->addWidget(makeCard(QStringLiteral("Inference backend"), &backendBody));

    auto* selRow = new QWidget;
    auto* selLayout = new QHBoxLayout(selRow);
    selLayout->setContentsMargins(0, 0, 0, 0);
    selLayout->setSpacing(0);
    m_backendGroup = new QButtonGroup(this);
    m_backendGroup->setExclusive(true);
    const QStringList opts{QStringLiteral("Auto"), QStringLiteral("DirectML"), QStringLiteral("CPU")};
    for (int i = 0; i < opts.size(); ++i) {
        auto* b = new QPushButton(opts[i]);
        b->setObjectName("Segment");
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setProperty("seg", i == 0 ? "left" : (i == opts.size() - 1 ? "right" : "mid"));
        m_backendGroup->addButton(b, i);
        selLayout->addWidget(b);
    }
    selLayout->addStretch(1);
    backendBody->addWidget(selRow);

    auto* activeRow = new QWidget;
    auto* activeLayout = new QHBoxLayout(activeRow);
    activeLayout->setContentsMargins(0, 4, 0, 0);
    activeLayout->setSpacing(10);
    auto* activeKey = new QLabel(QStringLiteral("Active"));
    activeKey->setObjectName("FieldLabel");
    m_backendVal = new QLabel(QStringLiteral("—"));
    m_backendVal->setObjectName("MetricValue");
    activeLayout->addWidget(activeKey);
    activeLayout->addWidget(m_backendVal);
    activeLayout->addStretch(1);
    backendBody->addWidget(activeRow);

    // --- Metrics card ---
    QVBoxLayout* metricsBody = nullptr;
    body()->addWidget(makeCard(QStringLiteral("Live metrics"), &metricsBody));
    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(24);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(1, 1);
    metricsBody->addLayout(grid);

    m_captureFps  = metricRow(grid, 0, QStringLiteral("Capture FPS"));
    m_inferFps    = metricRow(grid, 1, QStringLiteral("Inference FPS"));
    m_inferMs     = metricRow(grid, 2, QStringLiteral("Inference time"));
    m_renderMs    = metricRow(grid, 3, QStringLiteral("Render time"));
    m_latencyMs   = metricRow(grid, 4, QStringLiteral("End-to-end latency"));
    m_capQueue    = metricRow(grid, 5, QStringLiteral("Capture queue"));
    m_renderQueue = metricRow(grid, 6, QStringLiteral("Render queue"));

    body()->addStretch(1);

    // --- Wiring ---
    connect(m_backendGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (m_loading) return;
        hpb::InferenceBackend b = id == 0 ? hpb::InferenceBackend::Auto
                                : id == 1 ? hpb::InferenceBackend::DirectML
                                          : hpb::InferenceBackend::Cpu;
        m_controller->setBackend(b);
    });
    connect(m_controller, &hpb::AppController::backendChanged, this,
            [this](const QString& name) { m_backendVal->setText(name); });

    // Reflect current backend selection.
    m_loading = true;
    const auto cur = m_controller->backend();
    m_backendGroup->button(cur == hpb::InferenceBackend::Auto ? 0
                          : cur == hpb::InferenceBackend::DirectML ? 1 : 2)->setChecked(true);
    m_loading = false;
    m_backendVal->setText(m_controller->activeBackendName());

    m_timer = new QTimer(this);
    m_timer->setInterval(250);
    connect(m_timer, &QTimer::timeout, this, &PerformancePage::refreshMetrics);
    m_timer->start();
    refreshMetrics();
}

void PerformancePage::refreshMetrics()
{
    auto ms = [](double v) { return QStringLiteral("%1 ms").arg(v, 0, 'f', 1); };
    auto fps = [](double v) { return QStringLiteral("%1").arg(v, 0, 'f', 1); };

    m_captureFps->setText(fps(m_controller->captureFps()));
    m_inferFps->setText(fps(m_controller->inferenceFps()));
    const double inf = m_controller->lastInferenceMs();
    m_inferMs->setText(inf >= 0.0 ? ms(inf) : QStringLiteral("—"));
    m_renderMs->setText(ms(m_controller->lastRenderMs()));
    m_latencyMs->setText(ms(m_controller->lastEndToEndMs()));
    m_capQueue->setText(QString::number(m_controller->captureQueueDepth()));
    m_renderQueue->setText(QString::number(m_controller->renderQueueDepth()));
    m_backendVal->setText(m_controller->activeBackendName());
}
