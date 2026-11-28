# Third-party notices

Reeframe uses the following third-party software and assets. Each is
distributed under its own license, not under the Apache License that covers
the rest of this repository.

## Qt 6

- Website: https://www.qt.io
- License: GNU Lesser General Public License v3 (LGPLv3)
- Modules used: Core, Gui, Widgets, Quick, QuickControls2, Qml, Network,
  Multimedia, Sql, Svg, Test, QuickTest. Linguist tools are used at build
  time only.

Reeframe links to Qt dynamically and does not modify it. Anyone distributing
a build of Reeframe must comply with the LGPLv3: ship the Qt license texts,
keep the dynamic linking, and allow users to replace the Qt libraries with a
compatible version. See https://www.qt.io/licensing.

Qt Multimedia plays streams through its FFmpeg backend. The FFmpeg libraries
shipped with Qt are licensed under the LGPL v2.1 or later. See
https://ffmpeg.org/legal.html.

Qt is not included in this repository.

### In the Debian package

The `.deb` release bundles the unmodified Qt 6.8.3 shared libraries, plugins
and QML modules in `/opt/reeframe`, together with:

- FFmpeg 7.1 (libavcodec, libavformat, libavutil, libswresample, libswscale)
  as built by the Qt project, licensed under the LGPL v2.1 or later and
  configured without `--enable-gpl` or `--enable-nonfree`
- ICU 73.2, licensed under the Unicode License

The package contains no GPL-licensed library. The license texts are in
`/opt/reeframe/licenses`, and `/opt/reeframe/licenses/SOURCES.txt` says where
to get the source code of Qt, FFmpeg and ICU:

- Qt 6.8.3: https://download.qt.io/archive/qt/6.8/6.8.3/single/
- FFmpeg 7.1: https://ffmpeg.org/releases/ (tag `n7.1`)
- ICU 73.2: https://github.com/unicode-org/icu/releases/tag/release-73-2

The libraries in `/opt/reeframe/lib` can be replaced with your own builds of
the same versions.

## Tabler Icons

- Website: https://tabler.io/icons
- License: MIT
- Copyright (c) 2020-2026 Paweł Kuna
- Files: `assets/icons/tabler/*.svg`

The full license text is in `assets/icons/tabler/LICENSE`.
