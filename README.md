# hill-climb-racing-psp

[English](README.md) | [Русский](README.ru.md)

[![CI Build](https://github.com/Coosiks/hill-climb-racing-psp/actions/workflows/build.yml/badge.svg)](https://github.com/Coosiks/hill-climb-racing-psp/actions/workflows/build.yml)
[![Release](https://img.shields.io/github/v/release/Coosiks/hill-climb-racing-psp?label=release)](https://github.com/Coosiks/hill-climb-racing-psp/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

An unofficial, open-source **C++11** native fan port of *Hill Climb Racing (v1.30.0)* for **Sony PlayStation Portable (PSP)** and **PC (Windows & Linux / SDL2 / OpenGL)**.

> [!IMPORTANT]
> **Native C++11 engine — not a `.so` loader or emulator.** Physics run on **Box2D 2.3.1** (with backported `b2WheelJoint` translation limits from 2.4.1), while PSP rendering and audio target **`sceGu` / `sceAudio`** directly on the MIPS R4000 / Allegrex hardware. Zero copyrighted assets are included; see [BYO-APK Asset Conversion](#5-byo-apk-asset-conversion).

### Procedural Engine & Physics Previews
*Rendered via `tools/render_snapshots` with procedural placeholder textures and Box2D debug geometry (zero proprietary assets):*

| Stages, Bridges, Cave Ceilings & Mud | 10 Calibrated Vehicles & Driver Ragdolls |
| :---: | :---: |
| ![Stages Showcase](docs/images/stages_showcase.png) | <details><summary>Expand 10-Vehicle Box2D Physics Sheet</summary><br>![All 10 Vehicles Physics](docs/images/vehicles_physics.png)</details> |

---

## 1. Engineering Highlights (TL;DR)

| Area | Specification & Verified Guarantees |
| :--- | :--- |
| **Target Hardware** | PSP-1000/2000/3000/Street/Go (MIPS R4000, 24 MB user RAM, 2 MB VRAM) + PC (Windows & Linux / SDL2 / OpenGL) |
| **Performance & Memory** | **60 FPS** on PSP-1000, **0 heap allocations & 0 disk I/O in the gameplay loop** (`test_psp_budgets`), `<= 55` active Box2D bodies |
| **Rendering & Audio** | Batched `sceGu` 2D renderer, swizzled power-of-two `.tex` pipeline (`RGBA8888` / `RGBA4444` / `RGBA5551`), matte `480×272` console UI, lock-free SPSC streaming WAV mixer (22050 Hz mono) |
| **Persistence & Tooling** | Atomic binary saves (`HCRS v2` with CRC32 & `v1 -> v2` migration), chunked terrain & `.stg` parallax/zone packages, headless PNG snapshot verifier (`render_snapshots`), **5 asset-free CI parity test suites + 1 local asset test suite (6 total)** |

---

## 2. Content Roster (20 Vehicles × 20 Stages)

- **20 Vehicles (`config/vehicles.cfg`):**
  `Hill Climber` (Jeep), `Motocross Bike`, `Monster Truck`, `Race Car`, `Tractor`, `Hippie Van`, `Quad Bike`, `Tourist Bus`, `One Wheeler`, `Finger Screw`, `Police Car`, `Ambulance`, `Electric Car`, `Super Diesel 4x4`, `Rally Car`, `Dune Buggy`, `Truck`, `Minibike`, `Bigfinger`, `Dragster` — with multi-body driver/passenger ragdolls (`DriverRig`), roll cages, calibrated suspension/CoM geometry, per-vehicle fuel drain rates, dual-layer engine audio, and 4 upgrade slots.
- **20 Stages (`config/stages.cfg`):**
  `Countryside`, `Desert`, `Arctic`, `Moon`, `Highway`, `Cave`, `Mars`, `Forest`, `Mountain`, `Mudpool`, `Xmas`, `Alien Planet`, `Arctic Cave`, `Volcano`, `Beach`, `Rollercoaster`, `Night`, `Rooftops`, `Haunted`, `Northpole` — featuring deterministic `double`-precision heightfields, suspension bridges, cave/icicle ceilings, horizontal `Mud`/`Lava`/`Water` pits, physical destructible trees & snowmen, dynamic loops (`Rollercoaster`), headlamp night lighting (`Night`), rooftop facades & chimneys (`Rooftops`), zombie ragdolls/lightning/vampire cape (`Haunted`), sleigh & presents (`Northpole`), and compiled `.stg` parallax/prop packages.

### What's New in `v2.0.0`
- **1:1 Bonus & Stage Milestone System:** Per-stage progressive distance milestones (`Stage Level`, `%dm / %dm` HUD target, rolling coin payout) plus stunt & event bonuses (`AIR TIME`, `BIG AIR TIME`, `INSANE AIR TIME`, `FLIP`, `BACK FLIP`, `NECK FLIP`, `LOOP`, `WHEELIE`, `PRESENT DELIVERED!`).
- **Matte Console UI (`480×272`):** Unified dark-slate Garage (`STAGE` / `VEHICLE` / `TUNE`) with `4×` supersampled UI textures, clean HUD, Pause menu with **`HUD PEDALS`** toggle, and unified `DRIVER DOWN` / `OUT OF FUEL` summary card.
- **Save Format `HCRS v2`:** Automatic `v1 -> v2` migration preserving legacy progress while persisting per-stage milestone levels and the `HUD PEDALS` preference.
- **Haunted Vampire Costume & Seamless Cape:** 1:1 8-node cape physics rendered as a smooth continuous `TRIANGLE_STRIP` with `RGBA8888` alpha edges.

---

## 3. Architecture

```text
+-------------------------------------------------------------------+
|                      Game Loop (Fixed 60 Hz)                      |
+---------------------------------+---------------------------------+
                                  |
         +------------------------+------------------------+
         |                                                 |
+--------v----------------+                       +--------v----------------+
|    Physics & World      |                       |   Rendering & Audio     |
| - Box2D 2.3.1 + Limits  |                       | - Batched Renderer2D    |
| - Chunked Terrain       |                       | - Swizzled .tex / Font  |
| - PlayerCar & DriverRig |                       | - Lock-Free SPSC Audio  |
+--------+----------------+                       +--------+----------------+
         |                                                 |
+--------v-------------------------------------------------v--------+
|                    Platform Abstraction Layer                     |
|           (System, Config, PlayerInfo HCRS + CRC32)               |
+------------------------+------------------------+-----------------+
                         |                        |
             +-----------v----------+   +---------v-----------+
             |     PSP Platform     |   |     PC Platform     |
             | sceGu / sceAudio /   |   | SDL2 / OpenGL /     |
             | sceCtrl / MS I/O     |   | Headless Snapshots  |
             +----------------------+   +---------------------+
```

- `src/core/`: `System` (333 MHz PSP clock, eDRAM, input), `Config` (zero-alloc INI parser), `Game` (state machine & HUD), `PlayerInfo` (atomic `HCRS` binary saves with CRC32).
- `src/physics/`: `PhysicsWorld` (`b2World` + `b2ContactListener`), `Terrain` (chunked heightfield & bridges), `PlayerCar` (suspension, motor, air control), `DriverRig` (multi-body ragdoll).
- `src/graphics/`: `Renderer2D` (batched `sceGu` / OpenGL), `Texture` (swizzled POT `.tex`), `Font` (bitmap HUD rasterizer), `StageParallax`, `ParticleSystem`.
- `src/audio/`: `AudioEngine` (lock-free SPSC ring buffer WAV streaming + SFX mixer).
- `vendor/Box2D/`: Box2D 2.3.1 with backported `b2WheelJoint` linear translation limits (documented in [docs/VENDOR_PATCHES.md](docs/VENDOR_PATCHES.md)).

---

## 4. Build Instructions

### 4.1 PC Build & Tests (Linux / WSL2)
Requires `cmake >= 3.10`, a C++11 compiler, `libsdl2-dev`, and `libgl-dev`:

```bash
sudo apt-get update && sudo apt-get install -y build-essential cmake libsdl2-dev libgl-dev

cmake -B build-pc -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build-pc -j2

# Run the 5 asset-free parity test suites (headless CI mode)
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ctest --test-dir build-pc -LE assets --output-on-failure -j2

# Run all 6 parity test suites locally (5 asset-free + 1 assets; requires converted assets/ from Section 5)
ctest --test-dir build-pc --output-on-failure -j2

# Launch game
./build-pc/hcr_pc
```

### 4.2 Windows Build (MSVC / CMake)
Requires `cmake >= 3.10`, Visual Studio (MSVC) or MinGW-w64, and `SDL2-devel-*-VC.zip` (with `include/SDL2/*.h` or `vcpkg install sdl2:x64-windows`):

```powershell
cmake -B build-pc-win -S . -A x64 -DCMAKE_PREFIX_PATH="C:\path\to\SDL2"
cmake --build build-pc-win --config Release -j 2
ctest --test-dir build-pc-win -C Release -LE assets --output-on-failure -j 2
.\build-pc-win\Release\hcr_pc.exe
```

### 4.3 PSP Build (PSPSDK)
Requires the `pspdev` toolchain (`/opt/pspdev`) and Python 3 + `Pillow` (optional; falls back cleanly or uses pre-generated XMB art):

```bash
# Standard build (uses local assets/ for XMB art if present, else procedural fallback)
./tools/build_psp.sh

# Strictly asset-free public release build (procedural ICON0.PNG / PIC1.PNG)
PROCEDURAL_XMB=1 MAKEFLAGS=-j2 ./tools/build_psp.sh
```

> [!NOTE]
> Public GitHub Release builds of `EBOOT.PBP` are compiled via CI with `PROCEDURAL_XMB=1`, embedding clean-room procedural `ICON0.PNG` / `PIC1.PNG` artwork with zero copyrighted assets.

---

## 5. BYO-APK Asset Conversion

To respect intellectual property, **no original Fingersoft textures, audio, or binaries** are distributed in this repository or its releases. Extract and convert assets locally from your own legally obtained Android installation of *Hill Climb Racing* **v1.30.0** (requires `Pillow` and `ffmpeg` or `oggdec`; non-game ad/webview extras are automatically skipped):

```bash
python3 tools/convert_assets.py --apk <path_to_your_hcr_1.30.0.apk> --out assets
```

---

## 6. PSP / PPSSPP Installation & Controls

Copy the following layout to your PSP Memory Stick (`ms0:/PSP/GAME/HCR/`):

```text
ms0:/PSP/GAME/HCR/
├── EBOOT.PBP
├── config/
│   ├── physics.cfg
│   ├── stages.cfg
│   └── vehicles.cfg
└── assets/        <- generated locally via tools/convert_assets.py
```

Launch via XMB (**Game -> Memory Stick -> Hill Climb Racing**) on ARK-4 / PRO / ME CFW, or in **PPSSPP**.

### Controls (verified against `src/core/System.cpp`)

| Action | PSP Button | PC Keyboard |
| :--- | :--- | :--- |
| **Gas / Menu Next** | `R-Trigger` / `Cross` / `D-pad Right` | `E` / `PageDown` / `Space` / `Enter` / `D` / `Right` |
| **Brake / Menu Prev** | `L-Trigger` / `Square` / `D-pad Left` | `Q` / `PageUp` / `A` / `Left` |
| **Menu Navigation** | `D-pad Up/Down/Left/Right` | `W/S/A/D` or Arrow keys |
| **Select / Confirm** | `Cross` | `Space` / `Enter` |
| **Back / Exit** | `Circle` | `Backspace` |
| **Pause** | `Start` | `Escape` / `P` / `Pause` |
| **4th Slot / Select** | `Select` | `Tab` |
| **Quick Upgrade (1–4)** | `Triangle` / `Square` / `Circle` / `Select` | `1` (`I`), `2` (`J`), `3` (`K`), `4` (`L`) |

---

## 7. Documentation

- [10×10 Roadmap](docs/ROADMAP_10x10.md)
- [Architecture Specification](docs/architecture.md)
- [Build Guide](docs/build.md)
- [Fidelity Calibration Reference](docs/reference.md)
- [Vendor Patches (Box2D)](docs/VENDOR_PATCHES.md)
- [Changelog](CHANGELOG.md)
- [Contributing](CONTRIBUTING.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)
- [Security Policy](SECURITY.md)
- [Third-Party Notices](THIRD_PARTY_NOTICES.md)

---

## 8. Legal & Trademark Disclaimer

This project is an **unofficial open-source C++11 fan port** targeting PSP & PC using a Bring-Your-Own-Assets (BYO-APK) pipeline from a user's legally obtained *Hill Climb Racing* v1.30.0 Android installation. It is **not affiliated with, authorized, or endorsed by Fingersoft Ltd.** All original trademarks, names, and game assets belong to **Fingersoft Ltd.** The port source code is licensed under the [MIT License](LICENSE).
