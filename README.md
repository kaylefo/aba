# Jiggle Box — Hyper-Realistic Water

Interactive **SPH** (smoothed-particle hydrodynamics) water inside a glass box that shakes on its own.

## Run

```bash
cd water-sim
python3 -m http.server 8080
```

Open [http://localhost:8080](http://localhost:8080). Three.js is vendored under `vendor/` — no CDN required. Needs a browser with WebGL.

## Controls

| Input | Action |
|--------|--------|
| Drag | Orbit camera |
| Scroll | Zoom |
| Jiggle | How hard the box wanders / kicks |
| Viscosity | Fluid thickness |
| Fill | Water level (applies on change / Reset) |
| Hard shake | One sharp jolt |
| Reset | Re-pack particles to the fill level |

## How it works

- Particles live in **box-local space** with WCSPH density / pressure / viscosity.
- The box is driven by a spring-damper that picks random targets and occasional kicks.
- World acceleration is fed back as a **fictitious force** so the water sloshes when the box jiggles.
- Rendering: instanced water spheres (fresnel, beer-lambert color, caustic shimmer, foam) + physical glass walls + HDR environment.
