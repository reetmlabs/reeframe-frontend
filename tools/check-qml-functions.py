#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
"""Fails when QML gains JavaScript functions.

Logic belongs in C++, so QML keeps to layout, bindings and forwarding
signals. Every `function name(...)` and anonymous `function (...)` in
qml/**/*.qml and qml/**/*.js must be listed in the allowlist, which lists
the ones that existed when this check was added. The list may only shrink:
entries for functions that are gone must be removed, and with --base the
list may not gain entries the base branch doesn't have.

    tools/check-qml-functions.py                 check
    tools/check-qml-functions.py --base origin/main
    tools/check-qml-functions.py --write         rewrite the allowlist
"""

import argparse
import collections
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ALLOWLIST = ROOT / "tools" / "qml-functions-allowlist.txt"
ALLOWLIST_PATH = "tools/qml-functions-allowlist.txt"
FUNCTION = re.compile(r"\bfunction\b\s*(\w*)\s*\(")


def strip_comments_and_strings(text):
    """Blanks out comments and string literals, keeping line breaks."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif c in "\"'`":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(" " + "\n" * text.count("\n", i, j))
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def current_functions():
    found = collections.Counter()
    for path in sorted((ROOT / "qml").rglob("*")):
        if path.suffix not in (".qml", ".js"):
            continue
        code = strip_comments_and_strings(path.read_text(encoding="utf-8"))
        rel = path.relative_to(ROOT).as_posix()
        for match in FUNCTION.finditer(code):
            found[f"{rel}: {match.group(1) or '<anonymous>'}"] += 1
    return found


def parse_allowlist(text):
    entries = collections.Counter()
    for line in text.splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            entries[line] += 1
    return entries


def render(entries):
    lines = [
        "# JavaScript functions in QML that predate tools/check-qml-functions.py.",
        "# Remove an entry when its function moves to C++. Never add one.",
    ]
    for key in sorted(entries.elements()):
        lines.append(key)
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--base", help="git ref whose allowlist this one may not grow past")
    parser.add_argument("--write", action="store_true", help="rewrite the allowlist from the code")
    args = parser.parse_args()

    found = current_functions()
    if args.write:
        ALLOWLIST.write_text(render(found), encoding="utf-8")
        print(f"wrote {sum(found.values())} entries to {ALLOWLIST_PATH}")
        return 0

    allowed = parse_allowlist(ALLOWLIST.read_text(encoding="utf-8"))
    errors = []
    for key, count in (found - allowed).items():
        errors.append(f"new JavaScript function in QML: {key}" + (f" (x{count})" if count > 1 else ""))
    for key, count in (allowed - found).items():
        errors.append(f"allowlisted function is gone, remove it from {ALLOWLIST_PATH}: {key}")

    if args.base:
        shown = subprocess.run(["git", "show", f"{args.base}:{ALLOWLIST_PATH}"],
                               cwd=ROOT, capture_output=True, text=True)
        if shown.returncode == 0:
            for key in (allowed - parse_allowlist(shown.stdout)):
                errors.append(f"allowlist entry not in {args.base}: {key}")

    if errors:
        print("\n".join(errors), file=sys.stderr)
        print("\nMove the logic into C++ (a model or view model) and call it from QML.",
              file=sys.stderr)
        return 1
    print(f"ok: {sum(found.values())} allowlisted functions, none new")
    return 0


if __name__ == "__main__":
    sys.exit(main())
