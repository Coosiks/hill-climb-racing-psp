# Contributing

Thank you for your interest in contributing to **hill-climb-racing-psp**!

## Asset-Free & Legal Rules

To keep this project safe and respectful of intellectual property:

1. **Never commit copyrighted assets** (`.apk`, `.so`, `.png`, `.ogg`, `.wav`, `.tex`, `.fnt`, etc.) or extracted binary dumps/disassembly (`*.disasm`, `*.dump`, `audit_dump/`).
2. **Keep gameplay loop allocations and I/O at zero.** PSP-1000 targets 60 FPS inside a 24 MB user RAM / 2 MB VRAM budget with `<= 55` active Box2D bodies.
3. **Preserve third-party attributions.** Any changes inside `vendor/Box2D/` must be clearly marked per the zlib license and documented in [docs/VENDOR_PATCHES.md](docs/VENDOR_PATCHES.md).

## Development Workflow

1. Fork the repository and create a topic branch from `main`.
2. Build and verify the PC test suite:
   ```bash
   cmake -B build-pc -S . -DCMAKE_BUILD_TYPE=Release
   cmake --build build-pc -j2
   SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ctest --test-dir build-pc -LE assets --output-on-failure -j2
   ```
3. If you have the `pspdev` toolchain (or Docker `pspdev/pspdev:latest`), verify the PSP build:
   ```bash
   PROCEDURAL_XMB=1 ./tools/build_psp.sh
   ```
4. Keep commits focused and descriptive (Conventional Commits style preferred, e.g. `fix(physics): ...`, `docs: ...`).
5. Open a Pull Request using the repository PR template and confirm CI passes.
