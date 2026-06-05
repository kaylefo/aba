#pragma once

namespace hpb {

/// User-selectable inference backend for face detection.
///  - Auto: prefer DirectML (ONNX Runtime) → OpenCL-FP16 → CPU.
///  - DirectML: force ONNX Runtime + DirectML (falls back to CPU if unavailable).
///  - Cpu: OpenCV CPU.
enum class InferenceBackend { Auto, DirectML, Cpu };

} // namespace hpb
