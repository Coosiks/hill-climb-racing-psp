#!/usr/bin/env python3
import argparse
import hashlib
import io
import os
import sys
import tarfile
import zipfile

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
RELEASE_DIR = os.path.join(ROOT_DIR, "release")

os.makedirs(RELEASE_DIR, exist_ok=True)

README_CONTENT_TEMPLATE = """===================================================================
Hill Climb Racing - PSP & PC Fan Port ({version})
===================================================================

IMPORTANT LEGAL DISCLAIMER:
This is an unofficial, non-commercial, open-source C++11 fan port of
Hill Climb Racing for the PlayStation Portable (PSP) and PC.
Hill Climb Racing is a registered trademark of Fingersoft Ltd.
This package contains ZERO proprietary or copyrighted assets (textures,
sprites, audio, or game data).

All rights to the original game, vehicle designs, characters, sound effects,
and trademarks belong exclusively to Fingersoft Ltd.

===================================================================
1. SONY PLAYSTATION PORTABLE (PSP) INSTALLATION
===================================================================
Requirements:
- PSP-1000, PSP-2000, PSP-3000, or PSP Street (E1000) running Custom Firmware
  (e.g., 6.60/6.61 PRO-C, ME, or ARK-4), OR the PPSSPP emulator (v1.17+).

Installation Steps:
1. Copy the 'PSP' directory from this archive directly to the root of your
   Memory Stick (ms0:/).
   The path should be: ms0:/PSP/GAME/HCR/EBOOT.PBP
2. Obtain your legally owned copy of Hill Climb Racing for Android (v1.30.0 APK).
3. Use the asset converter script from the GitHub repository:
   https://github.com/Coosiks/hill-climb-racing-psp
   Run:
     python3 tools/convert_assets.py --apk path/to/hcr_1.30.0.apk --out ms0:/PSP/GAME/HCR/assets/
4. Launch "Hill Climb Racing" from the PSP Game -> Memory Stick menu.

Note: If launched without assets, the game will safely display an on-screen prompt
explaining that asset conversion is required.

===================================================================
2. CONTROLS (PSP)
===================================================================
- Gas / Accelerate / Tilt Up (Air, Backflip):   Cross [X] or R-Trigger
- Brake / Reverse / Tilt Down (Air, Frontflip): Square [] or L-Trigger
- Start Race / Select Option:                   Cross [X] or Start
- Garage Navigation (Vehicles/Stages/Upgrades): L / R Triggers
- Upgrades (Engine/Suspension/Tires/4th Slot):  Triangle / Square / Circle / Select
- Pause / In-Game Menu:                         Start
- Exit / Back:                                  Circle (O)

===================================================================
3. PC (WINDOWS) INSTALLATION
===================================================================
1. Extract hcr-pc-{version}-windows.zip to a folder (keep SDL2.dll next to hcr_pc.exe).
2. Convert assets from your legally owned HCR v1.30.0 Android APK:
     python tools/convert_assets.py --apk path\\to\\hcr_1.30.0.apk --out assets
3. Place the 'assets/' folder next to 'hcr_pc.exe' (alongside 'config/').
4. Double-click 'hcr_pc.exe' (or run it from terminal).

===================================================================
4. PC (LINUX) INSTALLATION
===================================================================
1. Extract the tar.gz archive to a directory.
2. Ensure SDL2 and OpenGL are installed:
   Ubuntu/Debian: sudo apt-get install -y libsdl2-2.0-0 libgl1-mesa-glx
3. Place converted assets in the 'assets/' folder next to the 'hcr_pc' binary.
4. Run:
   ./hcr_pc

Controls (PC - Windows & Linux):
- Gas:               D / Right Arrow / E / PageDown / Space / Enter
- Brake:             A / Left Arrow / Q / PageUp
- Select / Confirm:  Space / Enter
- Back / Exit:       Backspace
- Pause:             Escape / P / Pause
- 4th Slot / Select: Tab
- Upgrades (1-4):    1 (I), 2 (J), 3 (K), 4 (L)

===================================================================
5. PROJECT REPOSITORY & BUG REPORTS
===================================================================
GitHub:   https://github.com/Coosiks/hill-climb-racing-psp
Roadmap:  docs/ROADMAP_10x10.md
===================================================================
"""


def get_sha256(filepath):
    h = hashlib.sha256()
    with open(filepath, "rb") as f:
        while True:
            chunk = f.read(65536)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def find_first_existing(candidates):
    for cand in candidates:
        if cand and os.path.isfile(cand):
            return cand
    return None


def main():
    parser = argparse.ArgumentParser(description="Package PSP, Linux PC, and Windows PC release distributions.")
    parser.add_argument("--version", default="v1.0.0", help="Release version tag (e.g. v1.0.0)")
    parser.add_argument(
        "--targets",
        default="",
        help="Comma-separated targets to package (psp,linux,windows). Default: psp,linux plus windows if present.",
    )
    parser.add_argument("--windows-exe", default="", help="Optional explicit path to hcr_pc.exe")
    parser.add_argument("--sdl2-dll", default="", help="Optional explicit path to SDL2.dll")
    args = parser.parse_args()

    ver = args.version
    readme_content = README_CONTENT_TEMPLATE.format(version=ver)
    config_dir = os.path.join(ROOT_DIR, "config")
    cfg_files = ["physics.cfg", "vehicles.cfg", "stages.cfg"]

    win_exe_candidates = [
        args.windows_exe,
        os.path.join(ROOT_DIR, "build-pc-win", "Release", "hcr_pc.exe"),
        os.path.join(ROOT_DIR, "build-pc-win", "hcr_pc.exe"),
        os.path.join(ROOT_DIR, "build-pc", "Release", "hcr_pc.exe"),
        os.path.join(ROOT_DIR, "build-pc", "hcr_pc.exe"),
    ]
    win_exe_src = find_first_existing(win_exe_candidates)

    if args.targets:
        targets = [t.strip().lower() for t in args.targets.split(",") if t.strip()]
    else:
        targets = ["psp", "linux"]
        if win_exe_src:
            targets.append("windows")

    packaged_files = []

    if "psp" in targets:
        eboot_src = find_first_existing([
            os.path.join(ROOT_DIR, "EBOOT.PBP"),
            os.path.join(ROOT_DIR, "dist", "PSP", "GAME", "HCR", "EBOOT.PBP"),
        ])
        if not eboot_src:
            sys.exit("Error: EBOOT.PBP not found in root or dist/")

        psp_zip_filename = f"hcr-psp-{ver}.zip"
        psp_zip_path = os.path.join(RELEASE_DIR, psp_zip_filename)
        with zipfile.ZipFile(psp_zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
            zf.write(eboot_src, arcname="PSP/GAME/HCR/EBOOT.PBP")
            for cfg in cfg_files:
                zf.write(os.path.join(config_dir, cfg), arcname=f"PSP/GAME/HCR/config/{cfg}")
            zf.writestr("PSP/GAME/HCR/README.txt", readme_content)
        print(f"Created: {psp_zip_path} (size: {os.path.getsize(psp_zip_path)} bytes)")
        packaged_files.append(psp_zip_filename)

    if "linux" in targets:
        hcr_pc_src = find_first_existing([os.path.join(ROOT_DIR, "build-pc", "hcr_pc")])
        if not hcr_pc_src:
            sys.exit("Error: build-pc/hcr_pc not found. Run CMake PC build first.")

        pc_tar_filename = f"hcr-pc-{ver}-linux.tar.gz"
        pc_tar_path = os.path.join(RELEASE_DIR, pc_tar_filename)
        with tarfile.open(pc_tar_path, "w:gz") as tar:
            tar.add(hcr_pc_src, arcname=f"hcr-pc-{ver}/hcr_pc")
            for cfg in cfg_files:
                tar.add(os.path.join(config_dir, cfg), arcname=f"hcr-pc-{ver}/config/{cfg}")

            readme_data = readme_content.encode("utf-8")
            ti = tarfile.TarInfo(name=f"hcr-pc-{ver}/README.txt")
            ti.size = len(readme_data)
            ti.mode = 0o644
            tar.addfile(ti, io.BytesIO(readme_data))
        print(f"Created: {pc_tar_path} (size: {os.path.getsize(pc_tar_path)} bytes)")
        packaged_files.append(pc_tar_filename)

    if "windows" in targets:
        if not win_exe_src:
            sys.exit("Error: hcr_pc.exe not found. Run Windows CMake build first.")
        win_dir = os.path.dirname(win_exe_src)
        sdl2_dll_src = find_first_existing([
            args.sdl2_dll,
            os.path.join(win_dir, "SDL2.dll"),
            os.path.join(ROOT_DIR, "build-pc-win", "SDL2.dll"),
            os.path.join(ROOT_DIR, "build-pc", "SDL2.dll"),
        ])
        if not sdl2_dll_src:
            sys.exit("Error: SDL2.dll not found next to hcr_pc.exe or via --sdl2-dll.")

        win_zip_filename = f"hcr-pc-{ver}-windows.zip"
        win_zip_path = os.path.join(RELEASE_DIR, win_zip_filename)
        with zipfile.ZipFile(win_zip_path, "w", zipfile.ZIP_DEFLATED) as zf:
            zf.write(win_exe_src, arcname=f"hcr-pc-{ver}/hcr_pc.exe")
            zf.write(sdl2_dll_src, arcname=f"hcr-pc-{ver}/SDL2.dll")
            for cfg in cfg_files:
                zf.write(os.path.join(config_dir, cfg), arcname=f"hcr-pc-{ver}/config/{cfg}")
            zf.writestr(f"hcr-pc-{ver}/README.txt", readme_content)
        print(f"Created: {win_zip_path} (size: {os.path.getsize(win_zip_path)} bytes)")
        packaged_files.append(win_zip_filename)

    checksums_path = os.path.join(RELEASE_DIR, "checksums.txt")
    with open(checksums_path, "w", encoding="utf-8") as f:
        for filename in packaged_files:
            fpath = os.path.join(RELEASE_DIR, filename)
            sha = get_sha256(fpath)
            size = os.path.getsize(fpath)
            f.write(f"{sha}  {filename}  ({size} bytes)\n")

    with open(checksums_path, "r", encoding="utf-8") as f:
        print("\nChecksums:\n" + f.read())


if __name__ == "__main__":
    main()
