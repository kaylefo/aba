#include "app/SideBar.h"

#include <QPushButton>
#include <QButtonGroup>
#include <QLabel>
#include <QVBoxLayout>
#include <QPropertyAnimation>
#include <QResizeEvent>
#include <QPixmap>
#include <QPainter>
#include <QIcon>
#include <QFont>

namespace {
constexpr int kButtonHeight = 52;
constexpr int kIndicatorW   = 3;
constexpr int kIndicatorPad = 14;   // top/bottom inset of the accent bar
constexpr int kRailWidth    = 64;

// Render a Segoe MDL2 Assets glyph to a crisp pixmap icon. Using a pixmap
// bypasses the global QSS font-family so the icon font is honoured.
QIcon glyphIcon(const QChar& glyph, int px, const QColor& color)
{
    const qreal dpr = 2.0;
    QPixmap pm(QSize(px, px) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    QFont f(QStringLiteral("Segoe MDL2 Assets"));
    f.setPixelSize(px - 2);
    p.setFont(f);
    p.setPen(color);
    p.drawText(QRect(0, 0, px, px), Qt::AlignCenter, QString(glyph));
    p.end();
    return QIcon(pm);
}
}

SideBar::SideBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("SideBar");
    setFixedWidth(kRailWidth);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // --- Brand mark: compact "HPB" at the top of the rail. ---
    auto* brand = new QWidget(this);
    brand->setObjectName("BrandBlock");
    auto* brandLayout = new QVBoxLayout(brand);
    brandLayout->setContentsMargins(0, 18, 0, 16);
    brandLayout->setSpacing(0);

    auto* title = new QLabel(QStringLiteral("HPB"), brand);
    title->setObjectName("BrandTitle");
    title->setAlignment(Qt::AlignHCenter);
    title->setToolTip(QStringLiteral("HPB — Hairy Palantir Balls"));

    brandLayout->addWidget(title);
    root->addWidget(brand);

    // --- Navigation area (holds the entry buttons + sliding indicator). ---
    m_navArea = new QWidget(this);
    m_navArea->setObjectName("NavArea");
    auto* navLayout = new QVBoxLayout(m_navArea);
    navLayout->setContentsMargins(0, 6, 0, 8);
    navLayout->setSpacing(4);
    navLayout->addStretch(0);   // placeholder; entries inserted before stretch

    root->addWidget(m_navArea, 1);

    m_group = new QButtonGroup(this);
    m_group->setExclusive(true);

    m_indicator = new QWidget(m_navArea);
    m_indicator->setObjectName("NavIndicator");
    m_indicator->resize(kIndicatorW, kButtonHeight - 2 * kIndicatorPad);
    m_indicator->hide();

    m_anim = new QPropertyAnimation(m_indicator, "pos", this);
    m_anim->setDuration(220);
    m_anim->setEasingCurve(QEasingCurve::OutCubic);

    connect(m_group, &QButtonGroup::idClicked, this, [this](int id) {
        setCurrentIndex(id);
    });
}

int SideBar::addEntry(const QString& label, const QChar& glyph)
{
    const int index = m_buttons.size();

    auto* btn = new QPushButton(m_navArea);
    btn->setObjectName("NavButton");
    btn->setCheckable(true);
    btn->setFixedHeight(kButtonHeight);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFocusPolicy(Qt::NoFocus);
    btn->setToolTip(label);                 // icon-only rail; label shows on hover
    btn->setIcon(glyphIcon(glyph, 22, QColor(QStringLiteral("#8B94A3"))));
    btn->setIconSize(QSize(22, 22));

    auto* navLayout = qobject_cast<QVBoxLayout*>(m_navArea->layout());
    navLayout->insertWidget(index, btn);   // before the trailing stretch

    m_group->addButton(btn, index);
    m_buttons.push_back(btn);
    return index;
}

void SideBar::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_buttons.size() || index == m_current)
        return;
    const bool first = (m_current < 0);
    m_current = index;
    m_buttons[index]->setChecked(true);
    moveIndicatorTo(index, !first);
    emit currentChanged(index);
}

void SideBar::moveIndicatorTo(int index, bool animate)
{
    if (index < 0 || index >= m_buttons.size())
        return;
    QPushButton* btn = m_buttons[index];
    const QPoint btnPos = btn->mapTo(m_navArea, QPoint(0, 0));
    const int y = btnPos.y() + kIndicatorPad;
    const QPoint target(0, y);

    m_indicator->show();
    m_indicator->resize(kIndicatorW, btn->height() - 2 * kIndicatorPad);

    m_anim->stop();
    if (animate && m_indicator->pos().y() != 0) {
        m_anim->setStartValue(m_indicator->pos());
        m_anim->setEndValue(target);
        m_anim->start();
    } else {
        m_indicator->move(target);
    }
}

void SideBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (m_current >= 0)
        moveIndicatorTo(m_current, false);   // keep indicator aligned on resize
}
