#!/bin/sh
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
#
# Installs the given .deb with apt in a clean Debian or Ubuntu container, checks
# that every bundled library resolves, then starts the app headless with a
# defaults file and checks that it stays up and imports the default site.
# Run as root inside the container.
set -eu

deb=$(readlink -f "${1:?usage: test-install.sh <file.deb>}")
here=$(cd "$(dirname "$0")" && pwd)

. /etc/os-release
echo "== $PRETTY_NAME"

export DEBIAN_FRONTEND=noninteractive
apt-get update -qq
apt-get install -y -qq "$deb" > /tmp/apt.log 2>&1 || { cat /tmp/apt.log; exit 1; }
dpkg -s reeframe-frontend | sed -n 's/^Version: /installed reeframe-frontend /p'

sh "$here/check-bundle.sh" /opt/reeframe
test -x /usr/bin/reeframe
test -f /usr/share/applications/io.reeframe.vms.desktop
test -f /usr/share/icons/hicolor/256x256/apps/io.reeframe.vms.png
test -f /opt/reeframe/bin/qt.conf
test -f /opt/reeframe/licenses/Qt-LGPL-3.0.txt
test -f /opt/reeframe/licenses/SOURCES.txt

mkdir -p /etc/reeframe
# Direct mode holds several sites, so every entry is imported, in order.
printf '%s\n' '{"sites":[{"name":"This computer","url":"http://localhost:8080"},{"name":"Other","url":"http://127.0.0.1:1"}]}' \
    > /etc/reeframe/frontend-defaults.json

QT_QPA_PLATFORM=offscreen QT_DEBUG_PLUGINS=1 /usr/bin/reeframe > /tmp/reeframe.log 2>&1 &
pid=$!
sleep 6
if ! kill -0 "$pid" 2>/dev/null; then
    echo "reeframe exited early:"
    cat /tmp/reeframe.log
    exit 1
fi
kill "$pid"
wait "$pid" || true
echo "reeframe ran headless for 6 seconds (pid $pid)"

# Qt also probes for optional system libraries such as PipeWire; only a
# bundled file that fails to load counts as an error.
if grep -E '"/opt/reeframe/[^"]*" cannot load' /tmp/reeframe.log; then
    echo "a bundled plugin failed to load"
    exit 1
fi
echo "plugins loaded:"
grep -oE '"/opt/reeframe/[^"]*" loaded library' /tmp/reeframe.log | cut -d'"' -f2 | sort -u
grep -q '"/opt/reeframe/plugins/platforms/libqoffscreen.so" loaded library' /tmp/reeframe.log

db="$HOME/.local/share/Reeframe/Reeframe VMS/app.db"
apt-get install -y -qq sqlite3 > /dev/null 2>&1
sites=$(sqlite3 "$db" "SELECT s.name || ' ' || n.url FROM sites s JOIN nodes n ON n.site_id = s.id ORDER BY n.rowid" | paste -sd ';')
echo "sites after first start: $sites"
[ "$sites" = "This computer http://localhost:8080;Other http://127.0.0.1:1" ]
echo "install test passed on $PRETTY_NAME"
