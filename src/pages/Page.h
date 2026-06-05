#pragma once

#include <QWidget>

class QVBoxLayout;

/**
 * Base class for every sidebar page. Provides a consistent header (title +
 * subtitle) and a scrollable body layout that subclasses fill with content.
 */
class Page : public QWidget {
    Q_OBJECT
public:
    Page(const QString& title, const QString& subtitle, QWidget* parent = nullptr);
    /// Chromeless variant (no header, full-bleed body) for the hero stage.
    explicit Page(QWidget* parent);

protected:
    /// Layout to add page content into.
    QVBoxLayout* body() const { return m_body; }

    /// Convenience: a centered "coming in a later slice" placeholder card.
    void addPlaceholder(const QString& text);

private:
    QVBoxLayout* m_body = nullptr;
};
