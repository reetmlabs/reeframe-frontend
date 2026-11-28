#!/bin/sh
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Downloads every tarball listed in lgpl-sources.txt into <out-dir> and fails
# if any of them does not match its pinned SHA-256.
set -eu

out_dir=${1:?usage: fetch-sources.sh <out-dir>}
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out_dir"

grep -v '^#' "$here/lgpl-sources.txt" | while read -r sha256 name url; do
    [ -n "$sha256" ] || continue
    echo "Fetching $name"
    curl -fsSL --retry 3 -o "$out_dir/$name" "$url"
    echo "$sha256  $out_dir/$name" | sha256sum -c -
done
