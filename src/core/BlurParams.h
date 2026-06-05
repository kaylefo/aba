#pragma once

namespace hpb {

enum class BlurStyle { Gaussian, Pixelate };
enum class MaskShape { Ellipse, RoundedBox };

/**
 * Blur configuration shared between the LIVE knob and the Blur Settings page.
 * Lives in AppController so both pages mutate one source of truth and the
 * GPU view updates live.
 */
struct BlurParams {
    bool      enabled      = true;
    BlurStyle style        = BlurStyle::Gaussian;
    MaskShape shape        = MaskShape::Ellipse;
    float     strength     = 0.65f;  // 0..1 — the knob (maps to sigma / mosaic size)
    float     feather      = 0.35f;  // 0..1 — soft edge as a fraction of the ROI
    float     roiPadding   = 0.20f;  // 0..0.8 — expand the face box before masking
    bool      blurAllFaces = true;   // false => blur only the largest face
};

} // namespace hpb
