# Third-Party Notices

This project incorporates or links against the following third-party open-source libraries, whose licenses and copyright notices are preserved below:

## 1. Box2D (`vendor/Box2D/`)
- **Version:** 2.3.1 (with backported `b2WheelJoint` linear translation limits; see `docs/VENDOR_PATCHES.md`)
- **Copyright:** Copyright (c) 2006–2014 Erin Catto (http://www.box2d.org)
- **License:** zlib License

## 2. stb (`vendor/stb/`)
- **`stb_image.h` & `stb_vorbis.c`**
- **Copyright:** Sean Barrett and contributors
- **License:** Dual-licensed under MIT License or Public Domain (Unlicense)

## 3. SDL2 (PC Build Dependency)
- **License:** zlib License (`libsdl-org/SDL`, linked dynamically on Windows/Linux PC builds)

## 4. PSPSDK (PSP Target Build Toolchain)
- **License:** BSD-style open-source license (`pspdev/pspsdk`, statically linked hardware libraries for Sony PSP)

---

## Trademark & Game Assets Notice (BYOA)
This repository contains **only original C++11 source code, configuration files, procedural tools, and clean-room placeholders**. All original *Hill Climb Racing* trademarks, artwork, audio, and data assets belong exclusively to **Fingersoft Ltd.** and are **not** included in this repository or its GitHub Releases (Bring-Your-Own-Assets via `tools/convert_assets.py`).
