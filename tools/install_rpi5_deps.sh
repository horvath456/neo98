#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Install build and runtime dependencies for Neo98 on Raspberry Pi 5
# (Raspberry Pi OS / Debian Bookworm or Trixie, 64-bit / aarch64).
set -euo pipefail

if [[ "$(uname -s)" != "Linux" || "$(uname -m)" != "aarch64" ]]; then
    echo "Warning: expected Linux aarch64 (got $(uname -s) $(uname -m))." >&2
fi

sudo apt-get update
sudo apt-get install -y \
    git make patch \
    clang lld llvm \
    cmake ninja-build pkg-config python3 python3-venv \
    libsdl2-dev libgtk-3-dev zlib1g-dev libxxhash-dev \
    libvulkan-dev libshaderc-dev glslang-tools mesa-vulkan-drivers vulkan-tools \
    patchelf squashfs-tools \
    xwayland \
    qemu-system-x86 mtools cabextract tesseract-ocr nasm

echo
echo "Checking Vulkan devices (expect V3D / VideoCore VII on Raspberry Pi 5):"
if command -v vulkaninfo >/dev/null 2>&1; then
    vulkaninfo --summary 2>/dev/null | grep -E "deviceName|vendorID|driverName|apiVersion" || true
else
    echo "vulkaninfo not found; install vulkan-tools to inspect Vulkan drivers."
fi

echo
echo "Next steps:"
echo "  python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'"
echo "  python3 neo98.py build --target rpi5"
echo "  NEO98_GPU_TNL=1 NEO98_VSYNC=0 python3 neo98.py run --target rpi5"
