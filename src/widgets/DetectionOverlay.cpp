#include "widgets/DetectionOverlay.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QFont>

#include <algorithm>

namespace hpb {

DetectionOverlay::DetectionOverlay(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_TranslucentBackground);
}

void DetectionOverlay::setData(const QVector<FaceBox>& faces, const QSize& frameSize,
                               const QHash<int, QString>& labels)
{
    m_faces = faces;
    m_frameSize = frameSize;
    m_labels = labels;
    update();
}

void DetectionOverlay::setShowLandmarks(bool on)
{
    m_showLandmarks = on;
    update();
}

void DetectionOverlay::clear()
{
    m_faces.clear();
    update();
}

void DetectionOverlay::paintEvent(QPaintEvent*)
{
    if (m_faces.isEmpty() || m_frameSize.isEmpty())
        return;

    // Letterbox mapping: same fit the VideoView uses (preserve aspect ratio).
    const double ww = width();
    const double wh = height();
    const double fw = m_frameSize.width();
    const double fh = m_frameSize.height();
    const double scale = qMin(ww / fw, wh / fh);
    const double dispW = fw * scale;
    const double dispH = fh * scale;
    const double offX  = (ww - dispW) / 2.0;
    const double offY  = (wh - dispH) / 2.0;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor accent(61, 169, 252);    // #3DA9FC  enterprise cyan
    const QColor landmark(120, 220, 255); // soft cyan
    const QColor idChip(20, 28, 38);      // dark slate chip for name labels

    // Responsive typography + stroke: scale with the displayed video height so the
    // overlay reads correctly from a small window up to a maximized 4K stage.
    const int fontPx = std::clamp(int(dispH / 38.0), 11, 24);
    const double stroke = std::clamp(dispH / 360.0, 1.5, 3.5);
    const double radius = std::clamp(dispH / 90.0, 4.0, 10.0);
    const double lmR    = std::clamp(dispH / 240.0, 1.6, 4.5);

    QFont chipFont = p.font();
    chipFont.setPixelSize(fontPx);
    chipFont.setBold(true);
    p.setFont(chipFont);
    const QFontMetrics fm(p.font());
    const double chipH = fm.height() + fontPx * 0.35;
    const double pad   = fontPx * 0.55;

    // Draw lowest-confidence first so the strongest boxes/labels land on top.
    QVector<const FaceBox*> order;
    order.reserve(m_faces.size());
    for (const FaceBox& f : m_faces) order.push_back(&f);
    std::sort(order.begin(), order.end(),
              [](const FaceBox* a, const FaceBox* b) { return a->score < b->score; });

    auto chip = [&](const QRectF& r, const QColor& bg, const QColor& fg, const QString& t) {
        // 1px soft shadow for legibility on bright video, then the chip + text.
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 110));
        p.drawRoundedRect(r.translated(0, 1.0), radius * 0.6, radius * 0.6);
        p.setBrush(bg);
        p.drawRoundedRect(r, radius * 0.6, radius * 0.6);
        p.setPen(fg);
        p.drawText(r, Qt::AlignCenter, t);
    };

    for (const FaceBox* fp : order) {
        const FaceBox& f = *fp;
        const double rx = offX + f.x * scale;
        const double ry = offY + f.y * scale;
        const double rw = f.w * scale;
        const double rh = f.h * scale;
        const QRectF box(rx, ry, rw, rh);

        // Confirmed tracks (eligible for identity) are drawn solid; unconfirmed
        // (still blurred, but not yet enrolled) are faint so the overlay stays clean.
        QColor boxCol = accent;
        QPen pen(boxCol);
        if (!f.confirmed) {
            boxCol.setAlpha(120);
            pen.setColor(boxCol);
            pen.setStyle(Qt::DashLine);
            pen.setWidthF(stroke * 0.8);
        } else {
            pen.setWidthF(stroke);
        }
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, radius, radius);

        // Chips only for confirmed faces, and only when the box is large enough to
        // host them without clutter.
        if (f.confirmed && rw >= fontPx * 2.2) {
            const QString scoreTxt = QStringLiteral("%1%").arg(int(f.score * 100));
            const double sw = fm.horizontalAdvance(scoreTxt) + pad * 2;
            const QRectF scoreChip(rx, ry - chipH - 4, sw, chipH);
            chip(scoreChip, accent, Qt::white, scoreTxt);

            const QString name = m_labels.value(f.id);
            if (!name.isEmpty()) {
                const double nw = fm.horizontalAdvance(name) + pad * 2;
                const QRectF nameChip(rx + sw + 5, ry - chipH - 4, nw, chipH);
                chip(nameChip, idChip, QColor(120, 220, 255), name);
            }
        }

        if (m_showLandmarks) {
            p.setBrush(landmark);
            p.setPen(Qt::NoPen);
            for (int k = 0; k < 5; ++k) {
                const double lx = offX + f.lm[2 * k] * scale;
                const double ly = offY + f.lm[2 * k + 1] * scale;
                p.drawEllipse(QPointF(lx, ly), lmR, lmR);
            }
        }
    }
}

} // namespace hpb
