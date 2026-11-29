# ParaBrick 3D

2026 Computer Graphics Course Final Project — A self-built **C++17 + SDL2 + OpenGL ES 3.0** dual-mode engine (**Play Mode + Workshop Mode**) targeting **TrimUI Brick Pro** (`aarch64` / PowerVR GE8300 / `1024×768` 4:3 IPS) with a **PC Handheld Simulator Mode**.

## Repository Structure
- `ParaBrick3D/` — Main CMake C++17 engine & PC Handheld Simulator MVP
  - `src/platform/` — SDL2 + OpenGL ES 3.0 window (`1024×768`) & 1:1 handheld input mapping
  - `src/math/` — Self-built linear algebra (`Vec3`, `Mat4`, camera/projection math)
  - `src/renderer/` — GLES 3.0 shader pipeline, lit 3D room & primitive mesh rendering
  - `src/scene/` — Shared scene data (`Room`, `Entity`, `Transform`, `Light`, `Material`, `OrbitCamera`)
  - `src/gameplay/` — C++17 `PushSolver` (recursive push, `isWin()`, undo/redo) & level loader
  - `src/app/` — Main application loop (Play/Workshop mode toggle, camera & gameplay integration)
  - `tests/` — C++17 unit tests (`PushSolver`, win condition, level solvability)
- `ParaBrick3D_项目设计方案.md` — Consolidated design overview (Single Source of Truth)
- `GLOSSARY.md` — Domain glossary
- `docs/adr/` — Architecture Decision Records (`0001`–`0007`)
- `parabox-research/` — Static REA analysis notes, prototype JSON levels, and reference C++20 solver (raw evidence dumps excluded via `.gitignore`)

## Build & Run (Linux PC Simulator)
```bash
cmake -S ParaBrick3D -B ParaBrick3D/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ParaBrick3D/build -j
ctest --test-dir ParaBrick3D/build --output-on-failure
./ParaBrick3D/build/parabrick3d
```

## Team Collaboration
- Default branch: `main` (keep build & `ctest` green)
- Feature branches: `feat/<module>-<desc>` (e.g., `feat/renderer-shadow-map`, `feat/gameplay-fbo-portal`)
- Module split:
  - **Role 1 (Render / Geometry / Platform)**: `platform/`, `math/`, `geometry/`, `renderer/`, OBJ/MTL & PNG export, TrimUI cross-compilation
  - **Role 2 (Gameplay / Workshop / Levels)**: `gameplay/`, `scene/`, `app/`, JSON dual-layer I/O, built-in levels & HUD
- Never commit `Patrick's Parabox/` or raw `*-evidence.json` dumps (already in `.gitignore`).
