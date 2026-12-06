#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Graham Coulby
# Build GENER8-FM1 with fm1-base (base/).
#   ./build.sh                  app/build/gener8-usb.fwsc (dev package)
#   ./build.sh --host           the host simulator: app/build/host/gener8-usb_host
#   ./build.sh --release X.Y    a release package
#   JIELI_TOOLCHAIN  JieLi Linux toolchain (default: ~/.jieli/toolchain)
#   AC79_SDK         JieLi AC79 SDK, or a folder holding the three files the package needs
#                    (cpu/wl82/tools/uboot.boot, cfg_tool.bin, cfg/eq_cfg_hw.bin); default ~/fw-AC79_AIoT_SDK
#   CC               host compiler for --host (default: tools/host-cc)
set -e
cd "$(dirname "$0")"
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}"
export AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
export CC="${CC:-$(pwd)/tools/host-cc}"
[ -f base/tools/build.py ] || { echo "build.sh: no fm1-base in base/"; exit 1; }
exec python3 base/tools/build.py app "$@"
