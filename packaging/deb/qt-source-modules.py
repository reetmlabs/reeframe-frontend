# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
"""Prints the Qt source repositories (qtbase, qtdeclarative, ...) that the files
bundled under <app-dir>/lib, plugins and qml come from, using the SBOMs Qt ships
in <qt-dir>/sbom. Exits non-zero if a bundled file is in no SBOM and is not one
of the FFmpeg or ICU libraries, whose sources are listed separately."""

import glob
import os
import re
import sys

NON_QT = re.compile(r"^lib/lib(avcodec|avformat|avutil|swresample|swscale|icudata|icui18n|icuuc)\.so")
# Built from qtmultimedia's src/plugins/multimedia/ffmpeg/symbolstubs, which
# the binary SBOM does not list.
FFMPEG_STUBS = re.compile(r"^lib/libQt6FFmpegStub-")


def sbom_files(qt_dir):
    owner = {}
    for path in glob.glob(os.path.join(qt_dir, "sbom", "*.spdx")):
        name = os.path.basename(path)
        if name.endswith(".source.spdx"):
            continue
        repo = re.sub(r"-[0-9.]+\.spdx$", "", name)
        with open(path, encoding="utf-8") as f:
            for line in f:
                if line.startswith("FileName: ./"):
                    owner[line[len("FileName: ./"):].strip()] = repo
    return owner


def repo_of(rel, owner):
    if rel in owner:
        return owner[rel]
    if FFMPEG_STUBS.match(rel):
        return "qtmultimedia"
    # The deploy step copies libQt6Foo.so.6 as a file; the SBOM lists libQt6Foo.so.6.8.3.
    for path, repo in owner.items():
        if path.startswith(rel + "."):
            return repo
    # qmldir files are generated; they belong to the module of their directory.
    if os.path.basename(rel) == "qmldir":
        directory = os.path.dirname(rel) + "/"
        repos = {repo for path, repo in owner.items()
                 if path.startswith(directory) and "/" not in path[len(directory):]}
        if len(repos) == 1:
            return repos.pop()
    return None


def main(qt_dir, app_dir):
    owner = sbom_files(qt_dir)
    repos = set()
    unknown = []
    for top in ("lib", "plugins", "qml"):
        for dirpath, _, filenames in os.walk(os.path.join(app_dir, top)):
            for filename in filenames:
                rel = os.path.relpath(os.path.join(dirpath, filename), app_dir)
                repo = repo_of(rel, owner)
                if repo:
                    repos.add(repo)
                elif not NON_QT.match(rel):
                    unknown.append(rel)
    for repo in sorted(repos):
        print(repo)
    if unknown:
        print("error: bundled files in no Qt SBOM: " + ", ".join(sorted(unknown)), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
