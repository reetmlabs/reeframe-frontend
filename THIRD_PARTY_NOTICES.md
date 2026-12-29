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

Qt Multimedia plays streams through its FFmpeg backend, and live tiles decode
restreams with the same FFmpeg libraries (libavformat, libavcodec, libavutil,
libswscale), linked dynamically. The FFmpeg libraries shipped with Qt are
licensed under the LGPL v2.1 or later. See https://ffmpeg.org/legal.html.
The build uses the headers of FFmpeg n7.1, the release Qt builds from; they
are downloaded at configure time and are not part of this repository.

Qt is not included in this repository.

### In the Debian package

The `.deb` release bundles the unmodified Qt 6.8.3 shared libraries, plugins
and QML modules in `/opt/reeframe`, together with:

- FFmpeg 7.1 (libavcodec, libavformat, libavutil, libswresample, libswscale)
  as built by the Qt project, licensed under the LGPL v2.1 or later and
  configured without `--enable-gpl` or `--enable-nonfree`
- ICU 73.2, licensed under the Unicode License

The package contains no GPL-licensed library. The license texts are in
`/opt/reeframe/licenses`.

Each GitHub release attaches the exact source tarballs of these LGPL
components next to the `.deb`, and its `SHA256SUMS` file covers them:

- `qtbase-everywhere-src-6.8.3.tar.xz`
- `qtdeclarative-everywhere-src-6.8.3.tar.xz`
- `qtmultimedia-everywhere-src-6.8.3.tar.xz`
- `qtsvg-everywhere-src-6.8.3.tar.xz`
- `FFmpeg-n7.1.tar.gz`, the tarball the Qt project builds its FFmpeg
  libraries from

`/opt/reeframe/licenses/SOURCES.txt` links to these release assets and
describes how Qt builds FFmpeg. The pinned checksums are in
`packaging/deb/lgpl-sources.txt`. ICU 73.2 source:
https://github.com/unicode-org/icu/releases/tag/release-73-2

The libraries in `/opt/reeframe/lib` can be replaced with your own builds of
the same versions.

## libdatachannel

- Website: https://libdatachannel.org
- License: Mozilla Public License 2.0
- Copyright (c) Paul-Louis Ageneau and contributors
- Version: 0.25.0, unmodified, linked statically for WebRTC live video

The release archive also brings these, built in with it:

- libjuice, Mozilla Public License 2.0, Copyright (c) Paul-Louis Ageneau
- libSRTP, BSD 3-Clause, Copyright (c) Cisco Systems, Inc.
- usrsctp, BSD 3-Clause, Copyright (c) Randall Stewart, Michael Tuexen and
  contributors
- plog, MIT, Copyright (c) Sergey Podobry

It is built on OpenSSL, without GnuTLS, Nettle or Mbed TLS. The build
downloads the pinned archive
https://github.com/paullouisageneau/libdatachannel/releases/download/v0.25.0/libdatachannel-v0.25.0.zip
(see `cmake/LibDataChannel.cmake`); it is not part of this repository. The
Debian package carries the license texts in `/opt/reeframe/licenses` and
names the source archive in `SOURCES.txt`.

## Tabler Icons

- Website: https://tabler.io/icons
- License: MIT
- Copyright (c) 2020-2026 Paweł Kuna
- Files: `assets/icons/tabler/*.svg`

The full license text is in `assets/icons/tabler/LICENSE`.

## Inter

- Website: https://rsms.me/inter
- License: SIL Open Font License 1.1
- Copyright (c) 2016 The Inter Project Authors
- Files: `assets/fonts/Inter-Regular.ttf`, `assets/fonts/Inter-Medium.ttf`,
  `assets/fonts/Inter-SemiBold.ttf` (version 4.1, unmodified)

The full license text is in `assets/fonts/OFL.txt`.
