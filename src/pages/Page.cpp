#include "pages/Page.h"

#include <QLabel>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QFrame>

Page::Page(QWidget* parent)
    : QWidget(parent)
{
    // Chromeless hero: a full-bleed body, no header, no scroll chrome.
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto* bodyWidget = new QWidget(this);
    bodyWidget->setObjectName("HeroBody");
    m_body = new QVBoxLayout(bodyWidget);
    m_body->setContentsMargins(0, 0, 0, 0);
    m_body->setSpacing(0);
    outer->addWidget(bodyWidget, 1);
}

Page::Page(const QString& title, const QString& subtitle, QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(26, 24, 26, 22);
    outer->setSpacing(6);

    auto* titleLabel = new QLabel(title, this);
    titleLabel->setObjectName("PageTitle");
    outer->addWidget(titleLabel);

    auto* subtitleLabel = new QLabel(subtitle, this);
    subtitleLabel->setObjectName("PageSubtitle");
    subtitleLabel->setWordWrap(true);
    outer->addWidget(subtitleLabel);

    outer->addSpacing(18);

    // Scrollable body so content never clips on small windows.
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName("PageScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* bodyWidget = new QWidget(scroll);
    bodyWidget->setObjectName("PageBody");
    m_body = new QVBoxLayout(bodyWidget);
    m_body->setContentsMargins(0, 0, 0, 0);
    m_body->setSpacing(16);

    scroll->setWidget(bodyWidget);
    outer->addWidget(scroll, 1);
}

void Page::addPlaceholder(const QString& text)
{
    auto* card = new QFrame;
    card->setObjectName("PlaceholderCard");

    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(28, 28, 28, 28);

    auto* label = new QLabel(text, card);
    label->setObjectName("PlaceholderText");
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    layout->addWidget(label);
    m_body->addWidget(card);
    m_body->addStretch(1);
}
