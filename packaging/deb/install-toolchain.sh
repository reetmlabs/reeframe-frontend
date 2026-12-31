#!/bin/sh
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Installs the Debian 12 packages needed to build the .deb, then installs Qt
# into $1 with a pinned aqtinstall. Run as root inside a debian:12 container.
set -eu

QT_VERSION=6.8.3
AQT_VERSION=3.3.0
qt_root=${1:?usage: install-toolchain.sh <qt-install-dir>}

export DEBIAN_FRONTEND=noninteractive
apt-get update
apt-get install -y --no-install-recommends \
    build-essential cmake ninja-build git ca-certificates file \
    python3 python3-venv dpkg-dev \
    libgl-dev libegl-dev libxkbcommon-dev libfontconfig1 libglib2.0-0 \
    libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 \
    libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 \
    libxcb-xkb1 libxkbcommon-x11-0 libdbus-1-3 libssl3 libpulse0 libdrm2 libxrandr2 \
    libsecret-1-dev libssl-dev

if [ ! -x "$qt_root/$QT_VERSION/gcc_64/bin/qmake" ]; then
    python3 -m venv /tmp/aqt-venv
    /tmp/aqt-venv/bin/pip install --quiet "aqtinstall==$AQT_VERSION"
    # aqtinstall checks every downloaded archive against the SHA-256 that
    # download.qt.io publishes for it and fails on a mismatch.
    /tmp/aqt-venv/bin/aqt install-qt --outputdir "$qt_root" \
        linux desktop "$QT_VERSION" linux_gcc_64 -m qtmultimedia
fi
