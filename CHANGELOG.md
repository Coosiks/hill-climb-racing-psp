# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [2.0.0] - 2026-12-28

### Added
- **Full 20×20 Calibrated Roster (20 Vehicles × 20 Stages):**
  - Expanded vehicles with `Police Car`, `Ambulance`, `Electric Car`, `Super Diesel 4x4`, `Rally Car`, `Dune Buggy`, `Big Rig`, `Minibike`, `Big Finger`, and `Dragster`, including 1:1 multi-body driver/passenger rigs, roll cages, and dual-layer engine audio.
  - Expanded stages with `Xmas`, `Alien Planet`, `Arctic Cave`, `Volcano`, `Beach`, `Rollercoaster`, `Night`, `Rooftops`, `Haunted`, and `Northpole`, featuring compiled `.stg` parallax/zone packages, horizontal lava/water/mud pits, icicle ceilings, dynamic loops, headlamp lighting, vampire costume/cape, sleigh & presents, and ghost/zombie cemetery mechanics.
- **1:1 Bonus & Stage Milestone System:**
  - Per-stage progressive distance milestones (`Stage Level`) with calibrated rewards and rolling coin payout on Game Over.
  - Stunt & event bonuses (`AIR TIME`, `BIG AIR TIME`, `INSANE AIR TIME`, `FLIP`, `BACK FLIP`, `NECK FLIP`, `LOOP`, `WHEELIE`, `PRESENT DELIVERED!`).
- **Save Format `HCRS v2`:**
  - Automatic lossless migration from `HCRS v1` saves to `HCRS v2` (preserving legacy records, initializing milestone progress, and persisting the `HUD PEDALS` toggle).
- **Matte Console UI (`480×272`):**
  - Unified slate-gunmetal Garage (`STAGE` / `VEHICLE` / `TUNE`), crisp `4×` supersampled UI textures, clean HUD (`%dm / %dm` milestone target + optional pedals), Pause overlay (with `HUD PEDALS` toggle), and unified `DRIVER DOWN` / `OUT OF FUEL` summary card.

### Fixed
- **Vehicle & Rig Parity:** Fixed `Tractor` full-time AWD & `TIRES` upgrade slot mapping, `Hippie Van` 3-stage tire wear/burst/repair & radiator smoke layer, `Electric Car` boost persistence, `TouristBus` & `Truck` exhaust/ragdoll sync, and seamless continuous `TRIANGLE_STRIP` + `RGBA8888` rendering for the Haunted Vampire Cape.
- **Release & Repo Hygiene:** Updated CI/docs/CTest parity suite (`5` asset-free CI suites + `1` local asset suite = `6` total), added `THIRD_PARTY_NOTICES.md` and `CODE_OF_CONDUCT.md`, filtered APK ad/webview extras in `tools/convert_assets.py`, and ensured procedural XMB art (`PROCEDURAL_XMB=1`) for clean-room public releases.

---

## [1.0.1] - 2026-12-09

### Added
- **Native PSP Savedata (`sceUtilitySavedata`):**
  - Silent `AUTOLOAD` / `AUTOSAVE` persistence to `ms0:/PSP/SAVEDATA/HCRPSP000DATA00/` (`SAVE.BIN`, `PARAM.SFO`, `ICON0.PNG`), keeping player progress safe across PSPStore updates and game reinstalls.
  - Automatic one-time migration of legacy game-directory saves (`save.bin`, `save.bak`, `save.dat`) into native PSP Savedata on first launch.
  - XMB Savedata slot icon synced directly with the running `EBOOT.PBP` cover (with clean-room procedural fallback) and live progress summary (coins, unlocked stages, unlocked vehicles).
  - Deferred race save flush: earned coins and best distances commit in memory on crash/out-of-fuel and flush to PSP Savedata upon exiting Game Over (`RETRY` / `GARAGE`) or clean shutdown, eliminating Memory Stick hitching during crash ragdolls.

---

## [1.0.0] - 2026-12-05

### Added
- **10×10 Calibrated Roster (HCR v1.30.0):**
  - **10 Vehicles:** `jeep`, `motocross`, `monster_truck`, `race_car`, `tractor`, `hippievan`, `quadbike`, `touristbus`, `onewheeler`, `screwfinger` with multi-body driver/passenger ragdolls, aligned suspension/CoM geometry, and per-vehicle fuel drain rates.
  - **10 Stages:** `countryside`, `desert`, `arctic`, `moon`, `highway`, `cave`, `mars`, `forest`, `mountain`, `mudpool` with deterministic heightfield formulas, bridges, cave ceilings, mud viscosity, forest props, and lunar/mars gravity.
- **Unified HCR UI/UX & Polish:**
  - Analog RPM/Boost HUD dials, fuel bar, and shadowed HUD font.
  - Dark-gunmetal Garage UI with vehicle/stage carousels and upgrade cards.
  - Unified Pause overlay (with SFX/Music sliders) and Game Over summary screen.
  - Menu music (`bgmusic00`), HD splash fade, and PSP XMB art generator (`tools/gen_xmb_art.py`) with procedural fallback.
- **PSP-1000 Hardware Fixes & Budgets:**
  - Resolved real-hardware PSP-1000 issues across `hippievan`, `mars`, `mudpool` (60 FPS + calibrated viscosity), and `screwfinger` audio.
  - Verified **0 gameplay-loop heap allocations** (`test_psp_budgets`) and `<= 55` active Box2D bodies.
  - **22/22** automated CTest verification tests passing on PC (**20** asset-free CI unit tests + **2** local asset-integration tests).
