#pragma once

#include <QWidget>
#include <QVector>

class QPushButton;
class QButtonGroup;
class QPropertyAnimation;

/**
 * Left navigation menu (settings-app style). Exposes one entry per page and
 * emits currentChanged() when the selection changes. A small accent bar slides
 * to the active entry with a smooth animation.
 */
class SideBar : public QWidget {
    Q_OBJECT
public:
    explicit SideBar(QWidget* parent = nullptr);

    /// Add a navigation entry; returns its index.
    int addEntry(const QString& label, const QChar& glyph);

    void setCurrentIndex(int index);
    int  currentIndex() const { return m_current; }

signals:
    void currentChanged(int index);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void moveIndicatorTo(int index, bool animate);

    QButtonGroup*           m_group     = nullptr;
    QVector<QPushButton*>   m_buttons;
    QWidget*                m_indicator = nullptr;
    QPropertyAnimation*     m_anim      = nullptr;
    QWidget*                m_navArea   = nullptr;
    int                     m_current   = -1;
};
