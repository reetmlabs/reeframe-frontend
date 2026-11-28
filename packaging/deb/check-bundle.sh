#!/bin/sh
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Runs ldd on every ELF file under the given app directory (default
# /opt/reeframe) and fails if a library is not found, or if a Qt or FFmpeg
# library resolves to a copy outside that directory.
set -eu

app=${1:-/opt/reeframe}
status=0
count=0

for f in $(find "$app" -type f \( -name '*.so*' -o -perm -u+x \)); do
    [ "$(head -c 4 "$f" | tr -d '\177')" = ELF ] || continue
    count=$((count + 1))
    out=$(ldd "$f" 2>&1) || { echo "ldd failed: $f"; echo "$out"; status=1; continue; }
    if echo "$out" | grep -q 'not found'; then
        echo "unresolved in $f:"
        echo "$out" | grep 'not found'
        status=1
    fi
    foreign=$(echo "$out" | grep -E 'lib(Qt6|av|sw|icu)[^ ]* => ' | grep -v "=> $app/" || true)
    if [ -n "$foreign" ]; then
        echo "resolved outside $app in $f:"
        echo "$foreign"
        status=1
    fi
done

[ "$count" -gt 0 ] || { echo "no ELF files under $app"; exit 1; }
[ "$status" -eq 0 ] && echo "all libraries of $count ELF files resolve, Qt and FFmpeg from $app"
exit "$status"
