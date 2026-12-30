# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# A clean desktop session for the end-to-end tests: Xvfb, D-Bus, the
# accessibility bus and the Python AT-SPI bindings, plus the libraries the Qt
# xcb platform needs. Qt itself and the build are mounted at run time.
FROM ubuntu:24.04

RUN apt-get update \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
        xvfb dbus dbus-x11 at-spi2-core python3 python3-gi gir1.2-atspi-2.0 python3-pytest \
        libgl1 libegl1 libopengl0 libglib2.0-0t64 libfontconfig1 libfreetype6 fonts-dejavu-core \
        libxkbcommon0 libxkbcommon-x11-0 libx11-6 libx11-xcb1 libxcb1 libxcb-cursor0 \
        libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 \
        libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-render0 libxcb-shape0 libxcb-xkb1 \
        libxcb-xinerama0 libxcb-glx0 libdbus-1-3 libpulse0 libgssapi-krb5-2 libzstd1 \
        libbrotli1 libpng16-16t64 imagemagick \
    && rm -rf /var/lib/apt/lists/*
