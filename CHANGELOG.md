# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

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
  - Menu music (`bgmusic00`), HD splash fade, and PSP XMB art generator (`tools/gen_xmb_art.py`) with clean-room procedural fallback.
- **PSP-1000 Hardware Fixes & Budgets:**
  - Resolved real-hardware PSP-1000 issues across `hippievan`, `mars`, `mudpool` (60 FPS + calibrated viscosity), and `screwfinger` audio.
  - Verified **0 gameplay-loop heap allocations** (`test_psp_budgets`) and `<= 55` active Box2D bodies.
  - **22/22** automated CTest verification tests passing on PC (**20** asset-free CI unit tests + **2** local asset-integration tests).
