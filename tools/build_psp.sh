#!/bin/sh
set -e

if [ -d /opt/pspdev/bin ]; then
    export PSPDEV="${PSPDEV:-/opt/pspdev}"
    export PATH="/opt/pspdev/bin:$PATH"
elif [ -d /usr/local/pspdev/bin ]; then
    export PSPDEV="${PSPDEV:-/usr/local/pspdev}"
    export PATH="/usr/local/pspdev/bin:$PATH"
fi

cd "$(dirname "$0")/.."
mkdir -p build-psp/xmb

XMB_ARGS=""
USE_PROCEDURAL="${PROCEDURAL_XMB:-${CLEAN_ROOM_XMB:-0}}"
if [ "$USE_PROCEDURAL" = "1" ]; then
    XMB_ARGS="--assets /nonexistent"
fi

if [ -f build-psp/xmb/ICON0.PNG ] && [ -f build-psp/xmb/PIC1.PNG ] && [ "$USE_PROCEDURAL" != "1" ]; then
    echo "Using pre-generated XMB art in build-psp/xmb/"
elif command -v python3 >/dev/null 2>&1 && python3 -c "import PIL" 2>/dev/null; then
    python3 tools/gen_xmb_art.py build-psp/xmb $XMB_ARGS
elif [ -f build-psp/xmb/ICON0.PNG ] && [ -f build-psp/xmb/PIC1.PNG ]; then
    echo "Warning: python3/PIL unavailable; using existing XMB art in build-psp/xmb/"
else
    echo "Warning: python3/PIL unavailable and no XMB art found; building EBOOT.PBP without custom XMB art."
fi

MAKE_XMB_FLAGS=""
if [ -f build-psp/xmb/ICON0.PNG ] && [ -f build-psp/xmb/PIC1.PNG ]; then
    MAKE_XMB_FLAGS="PSP_EBOOT_ICON=build-psp/xmb/ICON0.PNG PSP_EBOOT_PIC1=build-psp/xmb/PIC1.PNG"
fi

make -f Makefile -j2 $MAKE_XMB_FLAGS
ls -lh EBOOT.PBP
