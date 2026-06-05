#pragma once

#include <QDialog>

namespace hpb { class UserBank; }

class QGridLayout;
class QLabel;

/**
 * A clean popup library of every captured photo for one person, with timestamps
 * and per-photo delete. Rebuilds when the bank changes.
 */
class PersonGalleryDialog : public QDialog {
    Q_OBJECT
public:
    PersonGalleryDialog(hpb::UserBank* bank, int userId, QWidget* parent = nullptr);

private slots:
    void rebuild();

private:
    hpb::UserBank* m_bank = nullptr;
    int            m_userId = -1;
    QLabel*        m_title = nullptr;
    QGridLayout*   m_grid = nullptr;
    QWidget*       m_gridHost = nullptr;
};
