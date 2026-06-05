#include "app/TitleBar.h"

#include <QToolButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QAbstractButton>

namespace {
// Segoe MDL2 Assets glyph code points (present on Windows 10/11).
const QChar kGlyphMinimize(0xE921);
const QChar kGlyphMaximize(0xE922);
const QChar kGlyphRestore(0xE923);
const QChar kGlyphClose(0xE8BB);

QToolButton* makeCaptionButton(const QString& objectName, const QString& glyph, QWidget* parent)
{
    auto* b = new QToolButton(parent);
    b->setObjectName(objectName);
    b->setText(glyph);
    b->setFocusPolicy(Qt::NoFocus);
    QFont f("Segoe MDL2 Assets");
    f.setPixelSize(10);
    b->setFont(f);
    b->setFixedSize(46, 40);
    b->setCursor(Qt::ArrowCursor);
    return b;
}
} // namespace

TitleBar::TitleBar(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("TitleBar");
    setFixedHeight(40);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 0, 0, 0);
    layout->setSpacing(0);

    m_wordmark = new QLabel(QStringLiteral("HPB"), this);
    m_wordmark->setObjectName("TitleWordmark");

    auto* tagline = new QLabel(QStringLiteral("Hairy Palantir Balls"), this);
    tagline->setObjectName("TitleTagline");

    layout->addWidget(m_wordmark);
    layout->addSpacing(10);
    layout->addWidget(tagline);
    layout->addStretch(1);

    m_btnMin   = makeCaptionButton("btnMin",   kGlyphMinimize, this);
    m_btnMax   = makeCaptionButton("btnMax",   kGlyphMaximize, this);
    m_btnClose = makeCaptionButton("btnClose", kGlyphClose,    this);

    layout->addWidget(m_btnMin);
    layout->addWidget(m_btnMax);
    layout->addWidget(m_btnClose);

    connect(m_btnMin,   &QToolButton::clicked, this, &TitleBar::onMinimize);
    connect(m_btnMax,   &QToolButton::clicked, this, &TitleBar::onMaximizeRestore);
    connect(m_btnClose, &QToolButton::clicked, this, &TitleBar::onClose);
}

bool TitleBar::isInteractiveAt(const QPoint& localPoint) const
{
    QWidget* child = childAt(localPoint);
    return qobject_cast<QAbstractButton*>(child) != nullptr;
}

void TitleBar::setMaximized(bool maximized)
{
    m_btnMax->setText(maximized ? kGlyphRestore : kGlyphMaximize);
}

void TitleBar::onMinimize()
{
    if (QWidget* w = window())
        w->showMinimized();
}

void TitleBar::onMaximizeRestore()
{
    QWidget* w = window();
    if (!w)
        return;
    if (w->isMaximized())
        w->showNormal();
    else
        w->showMaximized();
}

void TitleBar::onClose()
{
    if (QWidget* w = window())
        w->close();
}
