#pragma once

#include <QWidget>
#include <QVector>
#include <QHash>
#include <QString>
#include "core/Detection.h"

namespace hpb {

/**
 * Transparent overlay drawn on top of the VideoView. Maps face boxes (in
 * source-frame pixels) into the letterboxed video rectangle and paints
 * bounding boxes, landmarks and scores. Toggled by the LIVE page.
 */
class DetectionOverlay : public QWidget {
    Q_OBJECT
public:
    explicit DetectionOverlay(QWidget* parent = nullptr);

    void setData(const QVector<FaceBox>& faces, const QSize& frameSize,
                 const QHash<int, QString>& labels = {});
    void setShowLandmarks(bool on);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<FaceBox>    m_faces;
    QSize               m_frameSize;
    QHash<int, QString> m_labels;
    bool                m_showLandmarks = true;
};

} // namespace hpb
