<div align="center">

# HPB
### *Hairy Palantir Balls*

**A real-time privacy camera for Windows — detects every face and blurs it on the GPU.**

</div>

---

HPB takes a live camera feed (your webcam, or a phone connected over USB-C via Camo /
iVCam / EpocCam and friends), detects and tracks every face in real time, and blurs faces
with near-zero perceived latency. A knob sets blur strength 0–100%.

> The app name is shown as **HPB** with the line *"Hairy Palantir Balls"* centered beneath
> it throughout the UI.

## Requirements

- Windows 10/11 x64
- **Visual Studio 2022** with the *Desktop development with C++* workload (MSVC + Windows SDK)
- **CMake 3.25+** (the copy bundled with VS works)
- **Python 3.9+** on `PATH` (used to fetch the prebuilt Qt SDK)

## Build & run (one command each)

```powershell
# 1. Fetch the prebuilt Qt 6 SDK into C:\Qt  (~10 minutes, one time)
./tools/get-deps.ps1

# 1b. Fetch the prebuilt OpenCV SDK into C:\opencv  (~3 minutes, one time)
./tools/get-opencv.ps1

# 1c. Fetch ONNX Runtime + DirectML and the YuNet model  (one time)
./tools/get-onnx.ps1
./tools/get-model.ps1

# 2. Configure
cmake --preset windows-msvc

# 3. Build (Release)
cmake --build --preset windows-msvc

# 4. Run
./build/bin/Release/HPB.exe
```

`get-deps.ps1` installs [`aqtinstall`](https://github.com/miurahr/aqtinstall) and downloads
the official prebuilt Qt 6.10.3 (MSVC 2022 x64) binaries — **no Qt account required**. The
build step automatically runs `windeployqt` so the `.exe` runs straight from the build tree.

If you install Qt somewhere other than `C:\Qt\6.10.3\msvc2022_64`, update
`CMAKE_PREFIX_PATH` in [`CMakePresets.json`](CMakePresets.json).

## Why prebuilt SDKs instead of vcpkg manifest mode?

The project's stack mandate calls for vcpkg manifest mode. Building **Qt 6 from source via
vcpkg takes 1–3 hours and 20–40 GB of disk**, which was outside the available time/disk
budget. We instead consume **prebuilt** Qt (and, in later slices, OpenCV and ONNX Runtime +
DirectML) via `CMAKE_PREFIX_PATH`. [`vcpkg.json`](vcpkg.json) is retained to document the
intended dependency set. See [CLAUDE.md](CLAUDE.md) for the full rationale and architecture.

## Current status

**All 8 slices complete + "Operation X" enterprise overhaul.**

- ✅ Frameless custom window (native resize / Aero snap / drop shadow), custom title bar.
- ✅ **Workspace UI** (Operation X): a slim left **icon rail**, a persistent **live-video
  hero** in the center, and a collapsible **right drawer** (Devices / Blur / Performance /
  About) so the feed stays visible while you tune. **People** opens a full-width gallery.
  Enterprise **slate + cyan** theme, animated drawer/crossfade transitions, an animated
  capture **toggle switch**.
- ✅ **Enterprise re-ID**: decoupled gates — blur covers every face (high recall) while the
  People bank only enrols *confirmed*, quality-gated, de-duplicated identities (robust
  top-3-mean matching + quality-weighted embeddings + agglomerative auto-merge). A 14-clip
  sweep cut duplicate/ghost identities ~35→22 with single-person clips collapsing to one.
- ✅ **Rendering polish**: predict-to-present from *measured* latency (rolling EWMA), a
  responsive drop-shadowed detection overlay, quintic-smoothstep feather (no banding).
- ✅ **Devices page:** Media Foundation camera enumeration with friendly names, Refresh
  button, native resolution/FPS selectors, and a live Connected / No signal / Error
  indicator — wired to a real `FrameSource` (live camera **and** video-file implementations).
- ✅ **Live page:** zero-copy GPU video display (`QOpenGLWidget` textured quad, BGR→RGB
  shader, letterboxed), a capture thread, Start/Stop, and a toggleable HUD showing capture
  FPS and end-to-end latency. Launch with a video path (`HPB.exe <file>`) to auto-play it.
- ✅ **Face detection:** OpenCV **YuNet** (`cv::FaceDetectorYN`) per frame, with a toggleable
  bounding-box + landmark overlay, a live face counter, and real inference-time in the HUD.
  Model auto-loaded from `models/` (fetched by `tools/get-model.ps1`); missing-model is
  handled gracefully. *(GPU/DirectML backend selector comes in slice 7.)*
- ✅ **GPU face blur:** a real fragment-shader pipeline — separable Gaussian (two 1D passes
  into a downscaled ping-pong FBO) blended through a feathered **ellipse / rounded-box** mask,
  plus a **pixelate/mosaic** style. Wired to the on-page **blur knob** and a full **Blur
  Settings** page (style, mask shape, feather, ROI padding, all-faces vs largest-only), with
  instant live preview. Multiple faces supported.
- ✅ **Threaded pipeline + tracking:** a 3-stage pipeline — capture thread → inference thread
  → GUI render — joined by **bounded drop-oldest queues** so latency never builds a backlog.
  Per-face **Kalman** smoothing removes jitter, and a missed detection is **bridged** by the
  Kalman prediction so the blur never flickers off. Clean thread shutdown.
- ✅ **GPU inference + lock-on (performance pass):** YuNet runs on the GPU via **ONNX Runtime
  + DirectML** (auto-fallback to OpenCL-FP16 → CPU), an **Auto/DirectML/CPU** selector on the
  Performance page, and **adaptive detection** (downscaled input + periodic full-res). The
  tracker **predicts each face forward to display time** (velocity from the Kalman state) so
  the mask *leads* the motion — zero perceived lag — with a velocity-adaptive ROI and longer
  bridging. Measured: inference ~24 ms → **~3–14 ms**, end-to-end ~27 ms → **~5–8 ms**.
- ✅ **Performance page + persistence:** live capture/inference FPS, inference/render ms,
  end-to-end latency, queue depths and active backend; all settings (backend, blur, HUD,
  device) persist across launches via `QSettings`.
- ✅ **Identity bank (capture → re-ID) + smoothness refactor:** opt-in face capture builds a
  **People** bank — SFace 128-D embeddings re-identify the same person across outfits/sessions,
  `alignCrop` makes an intelligent profile photo, and `VideoView` repaints every refresh
  (render-side prediction) for buttery motion with embed-once-per-track cost. **Privacy:**
  off by default + an on-screen "● Identifying" indicator; **photos auto-delete after 30 days**
  (embeddings persist for long-term re-ID). Stored under `%LOCALAPPDATA%\HPB`.
  > ⚠️ This turns the blur tool into a biometric database — enable only with consent.
- ✅ **Robust re-identification:** quality-gated enrolment (size/frontality/sharpness),
  track-sticky identity, temporal-continuity assignment, and **same-frame co-presence**
  exclusion (people on screen together are never merged) + conservative auto-merge. Result:
  one person stays one identity across pose/clip changes, while a crowd yields distinct,
  non-duplicated people. Click a person's avatar to open a **photo library** of all their
  captures (timestamps, per-photo delete). Blur uses a linear-sampling Gaussian (fewer GPU
  fetches). *(ORT IoBinding was attempted but broke DirectML detection, so it's disabled in
  favour of the already-fast `Run` path.)*

- ✅ **Final polish + packaging (slice 8):** fade page transitions, error **toasts**
  (signal lost / model missing / file errors), expanded About, and a one-command **installer**.
  A telemetry sweep over all sample clips drove fixes that eliminated latency spikes (see below).

### Performance (measured via the built-in telemetry log)
With the QA fixes, per-frame end-to-end latency is **p50 ≈ 20 ms, p95 < 50 ms, no spikes**,
even on the 720p multi-face crowd clip (was ~1 s before fixing the per-sighting `autoMerge`
and switching the SFace recogniser off the broken OpenCL path). Inference ~4 ms (CPU@416) /
~3.5 ms (DirectML); GPU blur ~0.5 ms. Set `HPB_METRICS=<file.csv>` to log per-frame stats.

### Build the installer

```powershell
winget install -e --id JRSoftware.InnoSetup   # one time
cmake --build --preset windows-msvc           # ensure a Release build exists
./tools/make-installer.ps1                     # → dist/HPB-Setup.exe
```

> **Using a phone as the camera:** a USB iPhone/Android appears to Windows only as a *photo*
> device, not a webcam. Install a bridge app (**Camo**, **iVCam**, **EpocCam**, **DroidCam**);
> it creates a virtual camera that HPB lists automatically after **Refresh devices**.

## License

Internal / unreleased.
