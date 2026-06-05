#include "pages/PeoplePage.h"
#include "pages/PersonGalleryDialog.h"
#include "core/UserBank.h"
#include "widgets/ToggleSwitch.h"

#include <QEvent>
#include <QMouseEvent>

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPixmap>
#include <QFile>
#include <QDateTime>
#include <QInputDialog>
#include <QMessageBox>
#include <QLineEdit>

namespace {

QString agoText(qint64 ms)
{
    if (ms <= 0) return QStringLiteral("—");
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 d = (now - ms) / 1000;
    if (d < 60)    return QStringLiteral("%1s ago").arg(d);
    if (d < 3600)  return QStringLiteral("%1m ago").arg(d / 60);
    if (d < 86400) return QStringLiteral("%1h ago").arg(d / 3600);
    return QStringLiteral("%1d ago").arg(d / 86400);
}

} // namespace

PeoplePage::PeoplePage(hpb::AppController* controller, QWidget* parent)
    : Page(QStringLiteral("People"),
           QStringLiteral("Faces captured and re-identified across sessions. Photos auto-delete after 30 days."),
           parent)
    , m_controller(controller)
{
    // --- Capture control card ---
    auto* card = new QFrame;
    card->setObjectName("Card");
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(22, 18, 22, 20);
    cardLayout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("FACE CAPTURE"));
    title->setObjectName("CardTitle");
    cardLayout->addWidget(title);

    auto* hint = new QLabel(QStringLiteral(
        "Opt-in. When enabled, HPB stores face crops + embeddings to recognise people "
        "across outfits and sessions. This builds a biometric database — use responsibly."));
    hint->setObjectName("FieldHint");
    hint->setWordWrap(true);
    cardLayout->addWidget(hint);

    auto* row = new QWidget;
    auto* rowL = new QHBoxLayout(row);
    rowL->setContentsMargins(0, 0, 0, 0);
    rowL->setSpacing(10);
    m_captureToggle = new hpb::ToggleSwitch;
    m_captureLabel = new QLabel(QStringLiteral("Face capture"));
    m_captureLabel->setObjectName("FieldLabel");
    auto* clearBtn = new QPushButton(QStringLiteral("Clear all people"));
    clearBtn->setObjectName("Ghost");
    clearBtn->setCursor(Qt::PointingHandCursor);
    m_summary = new QLabel;
    m_summary->setObjectName("FieldHint");
    rowL->addWidget(m_captureToggle);
    rowL->addWidget(m_captureLabel);
    rowL->addSpacing(16);
    rowL->addWidget(clearBtn);
    rowL->addStretch(1);
    rowL->addWidget(m_summary);
    cardLayout->addWidget(row);

    if (!m_controller->recognizerAvailable()) {
        auto* warn = new QLabel(QStringLiteral(
            "⚠  Recognition model not found — run tools/get-model.ps1 and rebuild."));
        warn->setObjectName("FieldHint");
        warn->setWordWrap(true);
        cardLayout->addWidget(warn);
        m_captureToggle->setEnabled(false);
    }
    body()->addWidget(card);

    // --- People grid ---
    m_grid = new QWidget;
    m_gridLayout = new QGridLayout(m_grid);
    m_gridLayout->setContentsMargins(0, 8, 0, 0);
    m_gridLayout->setSpacing(14);
    m_gridLayout->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    body()->addWidget(m_grid);
    body()->addStretch(1);

    connect(m_captureToggle, &hpb::ToggleSwitch::toggled, this, &PeoplePage::onCaptureToggled);
    connect(clearBtn, &QPushButton::clicked, this, [this] {
        if (QMessageBox::question(this, QStringLiteral("Clear all people"),
                QStringLiteral("Delete every captured person and their photos?"))
            == QMessageBox::Yes) {
            m_controller->userBank()->clearAll();
        }
    });
    connect(m_controller->userBank(), &hpb::UserBank::changed, this, &PeoplePage::rebuild);

    m_captureToggle->setChecked(m_controller->captureEnabled());
    onCaptureToggled(m_controller->captureEnabled());
    rebuild();
}

bool PeoplePage::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        const QVariant uid = watched->property("uid");
        if (uid.isValid()) {
            openGallery(uid.toInt());
            return true;
        }
    }
    return Page::eventFilter(watched, event);
}

void PeoplePage::openGallery(int userId)
{
    auto* dlg = new PersonGalleryDialog(m_controller->userBank(), userId, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->open();
}

void PeoplePage::onCaptureToggled(bool on)
{
    m_controller->setCaptureEnabled(on);
    if (m_captureLabel)
        m_captureLabel->setText(on ? QStringLiteral("Face capture · ON")
                                   : QStringLiteral("Face capture · OFF"));
}

void PeoplePage::rebuild()
{
    // Clear the grid.
    QLayoutItem* item;
    while ((item = m_gridLayout->takeAt(0)) != nullptr) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }

    const auto users = m_controller->userBank()->users();
    m_summary->setText(QStringLiteral("%1 %2 captured")
                           .arg(users.size())
                           .arg(users.size() == 1 ? "person" : "people"));

    const int cols = 4;
    int idx = 0;
    for (const auto& u : users) {
        auto* cardW = new QFrame;
        cardW->setObjectName("PersonCard");
        cardW->setFixedWidth(180);
        auto* v = new QVBoxLayout(cardW);
        v->setContentsMargins(12, 12, 12, 12);
        v->setSpacing(6);

        auto* avatar = new QLabel;
        avatar->setObjectName("Avatar");
        avatar->setFixedSize(154, 154);
        avatar->setAlignment(Qt::AlignCenter);
        avatar->setCursor(Qt::PointingHandCursor);
        avatar->setToolTip(QStringLiteral("Click to view all photos"));
        avatar->setProperty("uid", u.id);
        avatar->installEventFilter(this);
        QPixmap pm;
        if (!u.profilePhoto.isEmpty() && QFile::exists(u.profilePhoto) &&
            pm.load(u.profilePhoto)) {
            avatar->setPixmap(pm.scaled(154, 154, Qt::KeepAspectRatioByExpanding,
                                        Qt::SmoothTransformation));
        } else {
            avatar->setText(QStringLiteral("no photo"));
        }
        v->addWidget(avatar);

        auto* name = new QLabel(u.name);
        name->setObjectName("PersonName");
        v->addWidget(name);

        auto* meta = new QLabel(QStringLiteral("%1 photos · %2")
                                    .arg(u.sightings.size()).arg(agoText(u.lastSeen)));
        meta->setObjectName("FieldHint");
        v->addWidget(meta);

        auto* btns = new QWidget;
        auto* btnL = new QHBoxLayout(btns);
        btnL->setContentsMargins(0, 0, 0, 0);
        btnL->setSpacing(8);
        auto* rename = new QPushButton(QStringLiteral("Rename"));
        rename->setObjectName("Ghost");
        rename->setCursor(Qt::PointingHandCursor);
        auto* del = new QPushButton(QStringLiteral("Delete"));
        del->setObjectName("Ghost");
        del->setCursor(Qt::PointingHandCursor);
        btnL->addWidget(rename);
        btnL->addWidget(del);
        v->addWidget(btns);

        const int uid = u.id;
        connect(rename, &QPushButton::clicked, this, [this, uid] {
            bool ok = false;
            const QString cur = m_controller->userBank()->nameFor(uid);
            const QString name = QInputDialog::getText(this, QStringLiteral("Rename person"),
                QStringLiteral("Name:"), QLineEdit::Normal, cur, &ok);
            if (ok && !name.isEmpty())
                m_controller->userBank()->renameUser(uid, name);
        });
        connect(del, &QPushButton::clicked, this, [this, uid] {
            m_controller->userBank()->removeUser(uid);
        });

        m_gridLayout->addWidget(cardW, idx / cols, idx % cols);
        ++idx;
    }
}
