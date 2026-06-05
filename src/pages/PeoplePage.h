#pragma once

#include "pages/Page.h"
#include "app/AppController.h"

class QPushButton;
class QLabel;
class QWidget;
class QGridLayout;
class QScrollArea;

namespace hpb { class ToggleSwitch; }

class PeoplePage : public Page {
    Q_OBJECT
public:
    explicit PeoplePage(hpb::AppController* controller, QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void rebuild();
    void onCaptureToggled(bool on);
    void openGallery(int userId);

private:
    hpb::AppController*  m_controller = nullptr;
    hpb::ToggleSwitch*  m_captureToggle = nullptr;
    QLabel*             m_captureLabel = nullptr;
    QLabel*             m_summary = nullptr;
    QWidget*           m_grid = nullptr;
    QGridLayout*       m_gridLayout = nullptr;
};
