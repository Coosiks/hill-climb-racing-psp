# Hill Climb Racing PSP — 10x10 Fidelity Roadmap

> **Disclaimer:** This project is an unofficial open-source C++11 fan port targeting Sony PSP & PC using a Bring-Your-Own-Assets (BYO-APK) pipeline from a user's legally obtained *Hill Climb Racing* v1.30.0 Android installation. It is not affiliated with or endorsed by Fingersoft.

## Phase 0: Foundation, Git & Tests

| Ticket | Description | Status |
| --- | --- | --- |
| `0.1a` | Read-only repo/git audit | `DONE` |
| `0.1b` | Backup branch, `.gitignore`, `ROADMAP_10x10.md` | `DONE` |
| `0.2a` | Build, test suite & offscreen rendering audit | `DONE` |
| `0.2b` | Test suite cleanup (10x10 roster), CTest integration & PSP-1000 budget harness | `DONE` |
| `0.2c` | Headless PC PNG snapshot generator | `DONE` |
| `0.3` | Repo cleanup, commit hygiene, push `10x10-baseline` | `DONE` |

## Phase 1: 10 Vehicles — Calibrated Fidelity

| ID | Vehicle | Status | Notes | PNG Verified | PSP Verified |
| --- | --- | --- | --- | --- | --- |
| `jeep` | Hill Climber | `DONE` | Calibrated driver rig, antenna, wheel z-order & suspension geometry | YES | YES |
| `motocross` | Motocross Bike | `DONE` | 7-body driver ragdoll & physics tuning | YES | YES |
| `monster_truck` | Monster Truck | `DONE` | Calibrated driver rig, antenna, CoM drop & suspension tuning | YES | YES |
| `race_car` | Race Car | `DONE` | Driver rig, downforce formula, antenna & suspension/CoM alignment | YES | YES |
| `tractor` | Tractor | `DONE` | Driver rig, 1.09m rear wheel, suspension, exhaust & steering hand grip | YES | YES |
| `hippievan` | Hippie Van | `DONE` | Driver & multi-body passenger rig, aligned scales & CoM/suspension | YES | YES |
| `quadbike` | Quad Bike | `DONE` | 7-body driver ragdoll, geometry & suspension alignment | YES | YES |
| `touristbus` | Tourist Bus | `DONE` | Wheels, chassis, driver & 3-passenger rig, broken-neck dangle | YES | YES |
| `onewheeler` | One Wheeler | `DONE` | 7-body standing ragdoll, behind-wheel z-order, horizontal shoe & tire geometry | YES | YES |
| `screwfinger` | Finger Screw | `DONE` | 2-circle driver rig & broken-neck `Kill()`, `driver_head_radius=0.30`, cockpit/screw geometry | YES | YES |

## Phase 2: 10 Stages — Calibrated Fidelity

| ID | Stage | Status | Notes | PNG Verified | PSP Verified |
| --- | --- | --- | --- | --- | --- |
| `countryside` | Countryside | `DONE` | Heightfield & clamp `1.5` (max amp `2.0`), `0.60` friction, `1.00` coin mult, `bgmusic01.ogg`, PSP-budgeted 8-plank/120m bridges (`34..38 <= 55` bodies) | YES | YES |
| `desert` | Desert | `DONE` | Heightfield & clamp `1.5`, `0.50` friction, `has_bridges=1` (8-plank/120m bridges, `34..38 <= 55` bodies) | YES | YES |
| `arctic` | Arctic | `DONE` | Heightfield (`t>2190` `0.875` domain warp + `2.5` clamp), `0.15` friction, snow weather, 8-plank/120m bridges (`40..44 <= 55` bodies) | YES | YES |
| `moon` | Moon | `DONE` | Heightfield & gravity `-3.5`, `0.80` friction, `0` bridges/obstacles (`18..22 <= 55` bodies) | YES | YES |
| `highway` | Highway | `DONE` | Heightfield, `0.40` friction, progressive fuel spacing `(5+(n*5)/4)*30m`, `0` bridges/obstacles (`18..22 <= 55` bodies) | YES | YES |
| `cave` | Cave | `DONE` | Heightfield clamp `2.5`, ceiling clearance `5.405..7.596m`, worst-case `28 <= 55` bodies | YES | YES |
| `mars` | Mars | `DONE` | Heightfield clamp `2.5`, cave ceiling (`has_ceiling=1`), reduced gravity | YES | YES |
| `forest` | Forest | `DONE` | Body budget `<= 55` enforced (`MAX_PHYS_TREES=4`), friction `0.60`, contact-gated tree physics | YES | YES |
| `mountain` | Mountain | `DONE` | Cave-surface terrain, clamp `1.8`, `has_bridges=1` (`34..38 <= 55` bodies) | YES | YES |
| `mudpool` | Mudpool | `DONE` | Smooth sloped mud fill + `RenderMudOverlay` wheel submersion (translucent white tint), `mExtraWheels` ground guard, `weather_type=3` (`18..22 <= 55` bodies) | YES | YES |

## Phase 3: PSP UI/UX, Controls & Tuning — `DONE`

- [x] D-pad menu navigation + `X` confirm/upgrade + `O` back/exit.
- [x] Classic HCR card/HUD styling (analog RPM/boost dials, fuel bar, pedals, shadowed font).
- [x] Dark-gunmetal Garage carousel, tune cards, Pause overlay, and Game Over screen.
- [x] Save format (`HCRS` + CRC32) verification.

## Phase 4: PSP-1000 Hardware Verification — `DONE`

- [x] RAM/VRAM/alloc/FPS profiling on PSP-1000 timing (`0` gameplay-loop heap allocations via `test_psp_budgets`).
- [x] Live PSP-1000 hardware fixes (`hippievan` jitter, `mars` caves/freeze, `mudpool` 60 FPS & viscosity, `screwfinger` audio).

## Phase 5: Polish & Release Packaging — `DONE`

- [x] Per-vehicle fuel drain, menu music (`bgmusic00`), and HD splash fade.
- [x] PSP XMB art generator (`tools/gen_xmb_art.py` + `tools/build_psp.sh`) with clean-room procedural fallback.
- [x] Clean `EBOOT.PBP` release packaging (`tools/build_release_packages.py`) for PSP Homebrew (`v1.0.0`).
