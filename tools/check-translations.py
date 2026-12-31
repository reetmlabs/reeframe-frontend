#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
"""Fails when a .ts file has a string without a finished translation.

Checks every message lupdate still finds in the sources (obsolete and
vanished ones are skipped): its translation must be finished, not empty,
and carry the same %1, %2 ... and %n placeholders as the source. Run
`cmake --build build --target update_translations` first to catch strings
the .ts file doesn't list yet.

    tools/check-translations.py i18n/reeframe-fe_de.ts
"""

import re
import sys
import xml.etree.ElementTree as ET

PLACEHOLDER = re.compile(r"%(?:L?\d+|n)")


def problems(path):
    for context in ET.parse(path).getroot().iter("context"):
        name = context.findtext("name")
        for message in context.iter("message"):
            translation = message.find("translation")
            kind = translation.get("type")
            if kind in ("vanished", "obsolete"):
                continue
            source = message.findtext("source") or ""
            if message.get("numerus") == "yes":
                texts = [form.text or "" for form in translation.findall("numerusform")]
            else:
                texts = [translation.text or ""]
            where = f"{name}: {source!r}"
            if kind == "unfinished":
                yield f"{where} is unfinished"
            elif not texts or not all(t.strip() for t in texts):
                yield f"{where} has an empty translation"
            else:
                wanted = sorted(set(PLACEHOLDER.findall(source)))
                for text in texts:
                    found = sorted(set(PLACEHOLDER.findall(text)))
                    if found != wanted:
                        yield f"{where} has placeholders {found}, the source {wanted}"


def main(paths):
    failed = False
    for path in paths:
        found = list(problems(path))
        for problem in found:
            print(f"{path}: {problem}")
        if found:
            failed = True
            print(f"{path}: {len(found)} string(s) to translate")
    return 1 if failed else 0


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(sys.argv[1:]))
