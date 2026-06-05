#include "pages/BlurPage.h"

#include <QFrame>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QButtonGroup>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSignalBlocker>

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
    body->setSpacing(12);
    v->addLayout(body);
    *outBody = body;
    return card;
}

// A two-option segmented control backed by a QButtonGroup (ids 0 and 1).
QWidget* makeSegmented(const QString& a, const QString& b, QButtonGroup** outGroup)
{
    auto* w = new QWidget;
    auto* h = new QHBoxLayout(w);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);
    auto* group = new QButtonGroup(w);
    group->setExclusive(true);
    const QStringList labels{a, b};
    for (int i = 0; i < labels.size(); ++i) {
        auto* btn = new QPushButton(labels[i]);
        btn->setObjectName("Segment");
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setProperty("seg", i == 0 ? "left" : "right");
        group->addButton(btn, i);
        h->addWidget(btn);
    }
    h->addStretch(1);
    *outGroup = group;
    return w;
}

QWidget* makeSlider(const QString& label, QSlider** outSlider, QLabel** outValue)
{
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(12);
    auto* l = new QLabel(label);
    l->setObjectName("FieldLabel");
    l->setFixedWidth(110);
    auto* s = new QSlider(Qt::Horizontal);
    s->setObjectName("BlurSlider");
    s->setRange(0, 100);
    s->setCursor(Qt::PointingHandCursor);
    auto* v = new QLabel;
    v->setObjectName("FieldLabel");
    v->setFixedWidth(42);
    h->addWidget(l);
    h->addWidget(s, 1);
    h->addWidget(v);
    *outSlider = s;
    *outValue = v;
    return row;
}

} // namespace

BlurPage::BlurPage(hpb::AppController* controller, QWidget* parent)
    : Page(QStringLiteral("Blur Settings"),
           QStringLiteral("Choose the blur style, mask shape, feathering and ROI padding, and how many faces to blur. Changes preview live."),
           parent)
    , m_controller(controller)
{
    // --- Style + scope card ---
    QVBoxLayout* styleBody = nullptr;
    body()->addWidget(makeCard(QStringLiteral("Style"), &styleBody));

    auto* styleRow = new QWidget;
    auto* styleRowL = new QHBoxLayout(styleRow);
    styleRowL->setContentsMargins(0, 0, 0, 0);
    styleRowL->setSpacing(12);
    auto* styleLbl = new QLabel(QStringLiteral("Blur style"));
    styleLbl->setObjectName("FieldLabel");
    styleLbl->setFixedWidth(110);
    styleRowL->addWidget(styleLbl);
    styleRowL->addWidget(makeSegmented(QStringLiteral("Gaussian"), QStringLiteral("Pixelate"),
                                       &m_styleGroup), 1);
    styleBody->addWidget(styleRow);

    auto* scopeRow = new QWidget;
    auto* scopeRowL = new QHBoxLayout(scopeRow);
    scopeRowL->setContentsMargins(0, 0, 0, 0);
    scopeRowL->setSpacing(12);
    auto* scopeLbl = new QLabel(QStringLiteral("Faces"));
    scopeLbl->setObjectName("FieldLabel");
    scopeLbl->setFixedWidth(110);
    scopeRowL->addWidget(scopeLbl);
    scopeRowL->addWidget(makeSegmented(QStringLiteral("All faces"), QStringLiteral("Largest only"),
                                       &m_scopeGroup), 1);
    styleBody->addWidget(scopeRow);

    // --- Mask card ---
    QVBoxLayout* maskBody = nullptr;
    body()->addWidget(makeCard(QStringLiteral("Mask"), &maskBody));

    auto* shapeRow = new QWidget;
    auto* shapeRowL = new QHBoxLayout(shapeRow);
    shapeRowL->setContentsMargins(0, 0, 0, 0);
    shapeRowL->setSpacing(12);
    auto* shapeLbl = new QLabel(QStringLiteral("Mask shape"));
    shapeLbl->setObjectName("FieldLabel");
    shapeLbl->setFixedWidth(110);
    shapeRowL->addWidget(shapeLbl);
    shapeRowL->addWidget(makeSegmented(QStringLiteral("Ellipse"), QStringLiteral("Rounded box"),
                                       &m_shapeGroup), 1);
    maskBody->addWidget(shapeRow);

    maskBody->addWidget(makeSlider(QStringLiteral("Feather"), &m_feather, &m_featherVal));
    maskBody->addWidget(makeSlider(QStringLiteral("ROI padding"), &m_padding, &m_paddingVal));

    // --- Strength card ---
    QVBoxLayout* strBody = nullptr;
    body()->addWidget(makeCard(QStringLiteral("Strength"), &strBody));
    strBody->addWidget(makeSlider(QStringLiteral("Blur amount"), &m_strength, &m_strengthVal));

    body()->addStretch(1);

    // --- Wiring ---
    connect(m_styleGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (!m_loading)
            m_controller->setBlurStyle(id == 0 ? hpb::BlurStyle::Gaussian
                                               : hpb::BlurStyle::Pixelate);
    });
    connect(m_shapeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (!m_loading)
            m_controller->setMaskShape(id == 0 ? hpb::MaskShape::Ellipse
                                               : hpb::MaskShape::RoundedBox);
    });
    connect(m_scopeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        if (!m_loading)
            m_controller->setBlurAllFaces(id == 0);
    });
    connect(m_strength, &QSlider::valueChanged, this, [this](int v) {
        if (!m_loading) m_controller->setBlurStrength(v / 100.0);
    });
    connect(m_feather, &QSlider::valueChanged, this, [this](int v) {
        if (!m_loading) m_controller->setFeather(v / 100.0);
    });
    connect(m_padding, &QSlider::valueChanged, this, [this](int v) {
        if (!m_loading) m_controller->setRoiPadding(v / 100.0 * 0.8);   // 0..0.8
    });

    connect(m_controller, &hpb::AppController::blurParamsChanged,
            this, &BlurPage::onBlurParamsChanged);

    onBlurParamsChanged(m_controller->blurParams());
}

void BlurPage::onBlurParamsChanged(const hpb::BlurParams& p)
{
    m_loading = true;

    m_styleGroup->button(p.style == hpb::BlurStyle::Gaussian ? 0 : 1)->setChecked(true);
    m_shapeGroup->button(p.shape == hpb::MaskShape::Ellipse ? 0 : 1)->setChecked(true);
    m_scopeGroup->button(p.blurAllFaces ? 0 : 1)->setChecked(true);

    const int strengthPct = int(p.strength * 100.0f + 0.5f);
    const int featherPct  = int(p.feather  * 100.0f + 0.5f);
    const int paddingPct  = int(p.roiPadding / 0.8f * 100.0f + 0.5f);

    { QSignalBlocker b(m_strength); m_strength->setValue(strengthPct); }
    { QSignalBlocker b(m_feather);  m_feather->setValue(featherPct); }
    { QSignalBlocker b(m_padding);  m_padding->setValue(paddingPct); }

    m_strengthVal->setText(QStringLiteral("%1%").arg(strengthPct));
    m_featherVal->setText(QStringLiteral("%1%").arg(featherPct));
    m_paddingVal->setText(QStringLiteral("%1%").arg(paddingPct));

    m_loading = false;
}
