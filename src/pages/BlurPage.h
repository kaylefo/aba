#pragma once

#include "pages/Page.h"
#include "app/AppController.h"

class QSlider;
class QLabel;
class QButtonGroup;

class BlurPage : public Page {
    Q_OBJECT
public:
    explicit BlurPage(hpb::AppController* controller, QWidget* parent = nullptr);

private slots:
    void onBlurParamsChanged(const hpb::BlurParams& params);

private:
    hpb::AppController* m_controller = nullptr;

    QButtonGroup* m_styleGroup = nullptr;
    QButtonGroup* m_shapeGroup = nullptr;
    QButtonGroup* m_scopeGroup = nullptr;
    QSlider*      m_strength = nullptr;
    QSlider*      m_feather  = nullptr;
    QSlider*      m_padding  = nullptr;
    QLabel*       m_strengthVal = nullptr;
    QLabel*       m_featherVal  = nullptr;
    QLabel*       m_paddingVal  = nullptr;

    bool m_loading = false;
};
