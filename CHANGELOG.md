# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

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
