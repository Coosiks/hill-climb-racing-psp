---
name: Development Task
about: Specify a targeted feature, physics calibration, or refactoring task
title: '[TASK] <title>'
labels: ['task']
assignees: ''
---

## 1. Goal & Objective
<!-- High-level description of what needs to be implemented or calibrated -->

## 2. Context & Background
<!-- Reference benchmark, mathematical basis, or hardware constraint -->

## 3. Targeted Files & Components
<!-- Exact paths of files to create or modify -->
- `src/...`
- `config/...`

## 4. Acceptance Criteria
- [ ] Compiles cleanly on both PC (CMake) and PSP (`PROCEDURAL_XMB=1 ./tools/build_psp.sh`).
- [ ] Asset-free parity tests pass (`ctest --test-dir build-pc -LE assets --output-on-failure`).
- [ ] No heap memory allocations in the hot game loop.
- [ ] Tested on target hardware / PPSSPP emulator without regression.

## 5. Verification Notes
<!-- Build output, test summary, or links to updated documentation (CONTRIBUTING.md / docs/build.md) -->
