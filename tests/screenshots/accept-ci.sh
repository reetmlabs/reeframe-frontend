#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Takes the screens a CI run rendered as the new baselines, for when a change
# to the look is intended. Needs the GitHub CLI.
#   tests/screenshots/accept-ci.sh <run-id>
# The run id is the number in the run's URL (.../actions/runs/<run-id>).
set -euo pipefail

if [ $# -ne 1 ]; then
    echo "usage: $0 <run-id>" >&2
    exit 2
fi
here="$(cd "$(dirname "$0")" && pwd)"
download="$(mktemp -d)"
trap 'rm -rf "$download"' EXIT

gh run download "$1" --name screenshots --dir "$download"
if ! compgen -G "$download/actual/*.png" >/dev/null; then
    echo "run $1 has no changed screens" >&2
    exit 1
fi
cp "$download"/actual/*.png "$here/baselines/"
echo "Updated:"
(cd "$download/actual" && ls -1 *.png)
