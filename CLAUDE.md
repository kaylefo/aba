# HPB
### *Hairy Palantir Balls*

A native Windows desktop **privacy camera**: it takes a live camera feed, detects and
tracks every face in real time, and blurs faces on the GPU with near-zero perceived
latency. A phone connected over USB-C (via Camo / iVCam / EpocCam, etc.) shows up as a
normal camera; the user just picks it from a dropdown.

> **Branding rule:** the app name is always shown as **HPB** with a smaller line centered
> beneath it reading *"Hairy Palantir Balls"* (a local phrase, not standard English).
> This appears in the sidebar brand block, the title bar, and the About page.

---

## Tech stack

| Concern        | Choice |
|----------------|--------|
| Build          | CMake 3.25+, Visual Studio 2022 (MSVC, C++20) |
| Dependencies   | **Prebuilt SDKs** (see note below), consumed via `CMAKE_PREFIX_PATH` |
| UI             | Qt 6 — Widgets for the app shell; QML/Quick + QRhi for the zero-copy video path (slice 3+) |
| Capture        | OpenCV `VideoCapture` with the **CAP_MSMF** (Media Foundation) backend |
| Face detection | OpenCV **YuNet** (`cv::FaceDetectorYN`) |
| GPU inference  | **ONNX Runtime + DirectML** execution provider, automatic CPU fallback |
| Smoothing      | Per-face **Kalman filter**; missed-detection bridging (see slice 6) |
| Blur           | GPU fragment shader — separable Gaussian over a feathered-ellipse face ROI; plus pixelate |
| Concurrency    | 3-stage pipeline (capture → inference → render) with bounded **drop-oldest** queues |
| Persistence    | `QSettings` (device, resolution, FPS, blur %, style, theme, HUD) |

### Dependency strategy (important deviation from the original spec)

The spec mandated **vcpkg manifest mode for every dependency**. Building Qt 6 from source
via vcpkg takes **1–3 hours and 20–40 GB** of disk — incompatible with the user's time
budget. We therefore use **prebuilt binaries**:

- **Qt 6.10.3** (`win64_msvc2022_64`) via `aqtinstall` → `C:\Qt` (`tools/get-deps.ps1`).
- **OpenCV** prebuilt Windows release (`opencv_world`, includes MSMF + dnn) — added in slice 4.
- **ONNX Runtime + DirectML** prebuilt release zip — added in slice 6.

`vcpkg.json` is kept in the repo to document the intended dependency set, but it is **not**
the active build path. `CMAKE_PREFIX_PATH` (set in `CMakePresets.json`) points CMake at the
prebuilt SDK locations.

---

## Architecture

```
                +-------------------+        bounded, drop-oldest queues
  FrameSource ->|  Capture thread   |---> [Q1] ---> Inference thread ---> [Q2] ---> Render thread
  (camera|file) +-------------------+                 (YuNet via ORT)               (QRhi blur shader)
```

- **`core/` (interfaces, no UI deps):**
  - `FrameSource` — abstract producer. Two real implementations: **live camera** (OpenCV
    MSMF) and **video file**, so the whole app is testable without a webcam. *(slice 2/3)*
  - `Frame` — ref-counted image buffer handed between stages without copies.
  - Pipeline stages connected by **bounded queues that drop the oldest frame under load**,
    so latency never grows a backlog. Clean cooperative shutdown of every thread. *(slice 6)*
- **`app/` (window shell):** `FramelessWindow` (custom Win32 frameless chrome),
  `TitleBar`, `SideBar` (a slim **icon rail**, animated selection), `MainWindow`
  (**workspace layout**: rail + persistent live-video hero + collapsible right drawer).
- **`pages/`:** the **Live hero** (chromeless `Page`) and the **People** gallery live in the
  center `QStackedWidget`; **Devices / Blur / Performance / About** render in the right
  contextual drawer that swaps with the rail selection, so the live video stays visible while
  tuning. The UI shell is decoupled from the pipeline; pages observe a controller. Theme:
  enterprise **slate + cyan** (`resources/theme/dark.qss`). Custom widgets:
  `widgets/ToggleSwitch` (animated capture opt-in), `widgets/Toast`.

### Re-ID design (decoupled gates)
Blur and identity are deliberately separate concerns. **Blur covers every plausible face**
(the tracker outputs all alive tracks incl. Kalman-bridged ones → maximal recall, a privacy
tool must never miss). The **People bank is strict**: only *confirmed* tracks (`hits≥2`,
`FaceBox::confirmed`) enrol, gated by a quality score; embeddings are quality-weighted with
lowest-quality eviction; matching uses a robust **top-3-mean** cosine (SFace-canonical
thresholds ~0.36); and an **agglomerative auto-merge** (centroid + avg-top-K linkage, runs
off the hot path) consolidates the same person across appearances. Co-presence exclusivity
prevents merging people seen together and resets per clip.

### Frameless window technique
`FramelessWindow` does **not** use `Qt::FramelessWindowHint`. Instead it keeps the native
window styles and strips the visible frame in `WM_NCCALCSIZE`, so resize, Aero snap,
min/max animations and the DWM drop shadow all keep working. `WM_NCHITTEST` provides the
resize borders and treats the title strip as the caption (except over the window buttons).
`WM_GETMINMAXINFO` clamps "maximized" to the monitor work area so the taskbar stays visible.

### Coding rules
Modern C++20: RAII everywhere, `std::unique_ptr`/`std::shared_ptr` (no raw owning pointers),
no global mutable state, capture/inference/render decoupled behind interfaces. Qt parent/child
ownership manages widget lifetimes.

---

## Threading model & performance targets

- Three threads, never blocking the UI thread; queues are size-1/2 and drop-oldest.
- Display is **zero-copy**: frames upload once to a GPU texture; no per-frame CPU↔GPU
  round-trips for display. Blur runs in a fragment shader.
- **Target: end-to-end latency < ~30 ms at 1080p on a mid-range GPU.** The Performance
  page reports real capture FPS, inference ms, render ms, queue depths, end-to-end latency,
  and the active backend (DirectML / CPU).

---

## Build order (vertical slices)

1. **(this slice)** CLAUDE.md + scaffold: CMake + vcpkg.json + frameless Qt6 window with
   left-sidebar navigation and all 5 pages switching cleanly.
2. Devices page: MSMF camera enumeration (friendly names) + refresh + resolution/FPS, real `FrameSource`.
3. Live page: zero-copy texture display + Start/Stop + FPS/latency HUD.
4. YuNet detection + bounding-box/landmark overlay toggle + face counter.
5. GPU Gaussian blur (feathered ellipse mask) wired to the knob; pixelate style + Blur Settings.
6. Kalman smoothing + missed-detection bridging + full 3-stage threaded pipeline.
7. Performance page real numbers + GPU backend selector; settings persistence.
8. Polish: theming, animations, error states, About; windeployqt + Inno Setup installer.

> **KCF note:** `cv::TrackerKCF` lives in opencv_contrib, which the prebuilt OpenCV build
> does not include. To stay on prebuilt OpenCV we bridge a missed detection with the Kalman
> filter's prediction (holding the last box briefly), optionally using a core tracker
> (`TrackerVit`/`TrackerMIL`). This is revisited and surfaced to the user at slice 6.

---

## Build & run

```powershell
# 1. one-time: fetch the prebuilt Qt + OpenCV + ONNX Runtime SDKs and the YuNet model
./tools/get-deps.ps1
./tools/get-opencv.ps1
./tools/get-onnx.ps1
./tools/get-model.ps1

# 2. configure + build
cmake --preset windows-msvc
cmake --build --preset windows-msvc

# 3. run
./build/bin/Release/HPB.exe
#    (optional: HPB.exe <video> auto-plays a file; HPB_METRICS=stats.csv logs per-frame telemetry)

# 4. package a distributable installer (one-time: winget install -e --id JRSoftware.InnoSetup)
./tools/make-installer.ps1     # → dist/HPB-Setup.exe
```
