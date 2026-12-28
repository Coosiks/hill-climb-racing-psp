## Description & Issue
Closes: `#...`

<!-- Summary of changes introduced by this pull request -->

## Checklist
- [ ] Compiles cleanly on PC (`cmake --build build-pc`).
- [ ] Compiles cleanly on PSP (`PROCEDURAL_XMB=1 ./tools/build_psp.sh`).
- [ ] Asset-free parity tests pass (`ctest --test-dir build-pc -LE assets --output-on-failure`).
- [ ] Zero dynamic heap allocations in active race loop.
- [ ] No copyrighted assets or proprietary binaries included (see `CONTRIBUTING.md` & `docs/build.md`).

## Verification Evidence
<!-- Attach build logs, test results, or safe procedural screenshots -->
