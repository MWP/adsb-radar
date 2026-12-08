#!/usr/bin/env bash
# Installs the system packages needed to build adsb-radar and the bundled readsb.
# Usage: ./scripts/prepare.sh
set -euo pipefail

if [ "$(uname -s)" = "Darwin" ]; then
    command -v brew >/dev/null || { echo "Homebrew is required: https://brew.sh" >&2; exit 1; }
    brew install cmake pkg-config
    echo "macOS: readsb is skipped by default, no further packages needed."
    exit 0
fi

SUDO=""
[ "$(id -u)" -eq 0 ] || SUDO="sudo"

if command -v apt-get >/dev/null; then
    $SUDO apt-get update
    $SUDO apt-get install -y build-essential cmake git pkg-config curl \
        libdrm-dev libgbm-dev libzstd-dev zlib1g-dev librtlsdr-dev libusb-1.0-0-dev \
        libncurses-dev libsoapysdr-dev libhackrf-dev libbladerf-dev libad9361-dev \
        libiio-dev libudev-dev libinput-dev libudev1
elif command -v dnf >/dev/null; then
    $SUDO dnf install -y gcc make cmake git pkgconf-pkg-config curl \
        libdrm-devel mesa-libgbm-devel libzstd-devel zlib-devel rtl-sdr-devel \
        libusb1-devel ncurses-devel SoapySDR-devel hackrf-devel bladeRF-devel \
        libad9361-devel libiio-devel systemd-devel libinput-devel
elif command -v pacman >/dev/null; then
    $SUDO pacman -S --needed --noconfirm base-devel cmake git pkgconf curl \
        libdrm mesa zstd zlib rtl-sdr libusb ncurses soapysdr hackrf bladerf \
        libad9361 libiio systemd-libs libinput
else
    echo "Unsupported distro: install the packages listed in README.md manually." >&2
    exit 1
fi

echo "Done. Next: ./build.sh"
