#include "pages/PersonGalleryDialog.h"
#include "core/UserBank.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QFrame>
#include <QPixmap>
#include <QFile>
#include <QDateTime>

PersonGalleryDialog::PersonGalleryDialog(hpb::UserBank* bank, int userId, QWidget* parent)
    : QDialog(parent)
    , m_bank(bank)
    , m_userId(userId)
{
    setObjectName("GalleryDialog");
    setWindowTitle(QStringLiteral("Photo library"));
    resize(720, 560);
    setStyleSheet(parent ? parent->window()->styleSheet() : QString());

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 18, 20, 18);
    root->setSpacing(12);

    auto* header = new QWidget;
    auto* headerL = new QHBoxLayout(header);
    headerL->setContentsMargins(0, 0, 0, 0);
    m_title = new QLabel;
    m_title->setObjectName("PageTitle");
    headerL->addWidget(m_title);
    headerL->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("Close"));
    close->setObjectName("Ghost");
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    headerL->addWidget(close);
    root->addWidget(header);

    auto* scroll = new QScrollArea;
    scroll->setObjectName("PageScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_gridHost = new QWidget;
    m_gridHost->setObjectName("PageBody");
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(12);
    m_grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    scroll->setWidget(m_gridHost);
    root->addWidget(scroll, 1);

    connect(m_bank, &hpb::UserBank::changed, this, &PersonGalleryDialog::rebuild);
    rebuild();
}

void PersonGalleryDialog::rebuild()
{
    QLayoutItem* item;
    while ((item = m_grid->takeAt(0)) != nullptr) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    const hpb::UserBank::User u = m_bank->userById(m_userId);
    m_title->setText(QStringLiteral("%1  ·  %2 photos").arg(u.name).arg(u.sightings.size()));

    const int cols = 4;
    int idx = 0;
    // Newest first.
    for (int s = u.sightings.size() - 1; s >= 0; --s) {
        const auto sight = u.sightings[s];
        auto* card = new QFrame;
        card->setObjectName("PersonCard");
        auto* v = new QVBoxLayout(card);
        v->setContentsMargins(8, 8, 8, 8);
        v->setSpacing(6);

        auto* img = new QLabel;
        img->setObjectName("Avatar");
        img->setFixedSize(150, 150);
        img->setAlignment(Qt::AlignCenter);
        QPixmap pm;
        if (QFile::exists(sight.photoPath) && pm.load(sight.photoPath))
            img->setPixmap(pm.scaled(150, 150, Qt::KeepAspectRatioByExpanding,
                                     Qt::SmoothTransformation));
        else
            img->setText(QStringLiteral("missing"));
        v->addWidget(img);

        const QDateTime dt = QDateTime::fromMSecsSinceEpoch(sight.ts);
        auto* when = new QLabel(dt.toString(QStringLiteral("MMM d, HH:mm")));
        when->setObjectName("FieldHint");
        v->addWidget(when);

        auto* del = new QPushButton(QStringLiteral("Delete"));
        del->setObjectName("Ghost");
        del->setCursor(Qt::PointingHandCursor);
        const QString path = sight.photoPath;
        connect(del, &QPushButton::clicked, this, [this, path] {
            m_bank->deletePhoto(m_userId, path);
        });
        v->addWidget(del);

        m_grid->addWidget(card, idx / cols, idx % cols);
        ++idx;
    }

    if (idx == 0) {
        auto* empty = new QLabel(QStringLiteral("No photos (they expire after 30 days)."));
        empty->setObjectName("FieldHint");
        m_grid->addWidget(empty, 0, 0);
    }
}
