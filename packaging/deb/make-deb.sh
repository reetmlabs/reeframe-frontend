#!/bin/bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Builds reeframe-frontend_<version>_amd64.deb and SHA256SUMS into <out-dir>
# from this source tree and the Qt in <qt-dir>. Meant to run in a debian:12
# container prepared by install-toolchain.sh.
set -euo pipefail

qt_dir=${1:?usage: make-deb.sh <qt-dir> <out-dir>}
out_dir=${2:?usage: make-deb.sh <qt-dir> <out-dir>}
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
qt_version=$(basename "$(dirname "$qt_dir")")
version=$(sed -n 's/^ *VERSION \([0-9][0-9.]*\)$/\1/p' "$src/CMakeLists.txt" | head -n 1)
work=$(mktemp -d)
root=$work/root
app=$root/opt/reeframe
deb=reeframe-frontend_${version}_amd64.deb

echo "Building reeframe-frontend $version with Qt $qt_version"

cmake -S "$src" -B "$work/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$qt_dir" \
    -DCMAKE_INSTALL_PREFIX=/opt/reeframe \
    -DREEFRAME_BUNDLE_QT=ON
cmake --build "$work/build" --target reeframe-fe -j"$(nproc)"
DESTDIR=$root cmake --install "$work/build"

# Desktop entry and icons belong in /usr/share so the app menu finds them.
mkdir -p "$root/usr/share"
mv "$app/share/applications" "$app/share/icons" "$root/usr/share/"
rmdir "$app/share"
sed -i 's/^Exec=.*/Exec=reeframe/' "$root/usr/share/applications/io.reeframe.vms.desktop"
install -D -m 755 "$here/reeframe" "$root/usr/bin/reeframe"

# The deploy step copies every plugin of each linked module. These are never
# loaded by the app: QML debugging, EGLFS device integrations, database
# drivers other than SQLite, and QtTest, which qmlimportscanner finds in tests/.
rm -rf "$app/plugins/qmltooling" "$app/plugins/egldeviceintegrations" "$app/qml/QtTest"
find "$app/plugins/sqldrivers" -type f ! -name libqsqlite.so -delete
rm -f "$app"/lib/libQt6Test.so* "$app"/lib/libQt6QuickTest.so* "$app"/lib/libQt6Egl[Ff][Ss]*.so*
# The offscreen platform runs the app without a display, for diagnostics and tests.
install -m 755 "$qt_dir/plugins/platforms/libqoffscreen.so" "$app/plugins/platforms/"
strip --strip-unneeded "$app/bin/reeframe-fe"

# Licenses: the app's own, Qt's LGPLv3 (with the GPLv3 it builds on), FFmpeg's
# LGPLv2.1, ICU's, libdatachannel's and its parts', and where to get the
# matching sources.
lic=$app/licenses
mkdir -p "$lic"
cp "$src/LICENSE" "$lic/Reeframe-LICENSE.txt"
cp "$src/NOTICE" "$lic/Reeframe-NOTICE.txt"
cp "$src/THIRD_PARTY_NOTICES.md" "$lic/THIRD_PARTY_NOTICES.md"
cp "$src/assets/icons/tabler/LICENSE" "$lic/Tabler-Icons-LICENSE.txt"
cp /usr/share/common-licenses/LGPL-3 "$lic/Qt-LGPL-3.0.txt"
cp /usr/share/common-licenses/GPL-3 "$lic/Qt-GPL-3.0.txt"
cp /usr/share/common-licenses/LGPL-2.1 "$lic/FFmpeg-LGPL-2.1.txt"
cp "$here/licenses/ICU-LICENSE.txt" "$lic/ICU-LICENSE.txt"
cp "$here/licenses/QtKeychain-LICENSE.txt" "$lic/QtKeychain-LICENSE.txt"
rtc=$work/build/_deps/libdatachannel-src
cp "$rtc/LICENSE" "$lic/libdatachannel-MPL-2.0.txt"
cp "$rtc/deps/libjuice/LICENSE" "$lic/libjuice-MPL-2.0.txt"
cp "$rtc/deps/libsrtp/LICENSE" "$lic/libsrtp-LICENSE.txt"
cp "$rtc/deps/usrsctp/LICENSE.md" "$lic/usrsctp-LICENSE.txt"
cp "$rtc/deps/plog/LICENSE" "$lic/plog-LICENSE.txt"
ffmpeg_report=$(python3 "$here/ffmpeg-license.py" "$app/lib")

# The source tarballs in lgpl-sources.txt must be exactly those of the Qt
# repositories the bundled files come from and of the bundled FFmpeg version.
ffmpeg_version=$(printf '%s\n' "$ffmpeg_report" | sed -n 's/^FFmpeg version: //p')
expected=$( (python3 "$here/qt-source-modules.py" "$qt_dir" "$app" |
    sed "s/\$/-everywhere-src-$qt_version.tar.xz/"; echo "FFmpeg-n$ffmpeg_version.tar.gz") | sort)
listed=$(grep -v '^#' "$here/lgpl-sources.txt" | awk 'NF { print $2 }' | sort)
if [ "$expected" != "$listed" ]; then
    echo "error: lgpl-sources.txt does not match the bundled components"
    diff <(echo "$expected") <(echo "$listed") || true
    exit 1
fi
release_url=https://github.com/reetmlabs/reeframe-frontend/releases/download/v$version
assets=$(echo "$listed" | sed "s|^|  $release_url/|")
ldc_version=$(sed -n 's|.*/releases/download/v\([0-9.]*\)/.*|\1|p' "$src/cmake/LibDataChannel.cmake")
ldc_sha256=$(sed -n 's/^set(_ldc_sha256 "\([0-9a-f]*\)")$/\1/p' "$src/cmake/LibDataChannel.cmake")
[ -n "$ldc_version" ] && [ -n "$ldc_sha256" ] || { echo "error: no libdatachannel version"; exit 1; }
awk -v assets="$assets" -v qt="$qt_version" -v ldc="$ldc_version" -v ldcsum="$ldc_sha256" \
    '{ gsub(/@QT_VERSION@/, qt); gsub(/@LIBDATACHANNEL_VERSION@/, ldc); gsub(/@LIBDATACHANNEL_SHA256@/, ldcsum) }
     $0 == "@SOURCE_ASSETS@" { print assets; next } { print }' \
    "$here/SOURCES.in" > "$lic/SOURCES.txt"
printf '%s\n' "$ffmpeg_report" >> "$lic/SOURCES.txt"
install -D -m 644 "$here/copyright" "$root/usr/share/doc/reeframe-frontend/copyright"

# Depends comes from the ELF files themselves, resolved against Debian 12,
# plus OpenSSL, which Qt loads at runtime for TLS (the app's WebRTC links it), and
# bzip2, which dpkg-shlibdeps skips because its SONAME does not match the file.
mkdir -p "$work/shlibs/debian"
printf 'Source: reeframe-frontend\n\nPackage: reeframe-frontend\nArchitecture: amd64\n' \
    > "$work/shlibs/debian/control"
mapfile -t elves < <(find "$app" -type f -exec sh -c 'file -b "$1" | grep -q "^ELF"' _ {} \; -print)
depends=$(cd "$work/shlibs" && dpkg-shlibdeps -O -l"$app/lib" --ignore-missing-info "${elves[@]}" \
    2>"$work/shlibdeps.log" | sed -n 's/^shlibs:Depends=//p')
depends="$depends, libbz2-1.0, libssl3"
installed_size=$(du -sk --exclude=DEBIAN "$root" | cut -f1)

mkdir -p "$root/DEBIAN"
sed -e "s/@VERSION@/$version/" -e "s/@QT_VERSION@/$qt_version/" \
    -e "s/@INSTALLED_SIZE@/$installed_size/" -e "s/@DEPENDS@/$depends/" \
    "$here/control.in" > "$root/DEBIAN/control"

"$here/check-bundle.sh" "$app"

mkdir -p "$out_dir"
dpkg-deb --root-owner-group -Zxz --build "$root" "$out_dir/$deb"
(cd "$out_dir" && sha256sum "$deb" > SHA256SUMS)

echo
cat "$root/DEBIAN/control"
echo
echo "$ffmpeg_report"
ls -l "$out_dir"
rm -rf "$work"
