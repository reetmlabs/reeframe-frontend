# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0
"""Prints the FFmpeg version and the license and configure flags that each
bundled FFmpeg library reports about itself, and exits non-zero if any of them
is GPL or nonfree."""

import ctypes
import os
import sys

LIBRARIES = [
    ("libavutil.so.59", "avutil"),
    ("libswresample.so.5", "swresample"),
    ("libswscale.so.8", "swscale"),
    ("libavcodec.so.61", "avcodec"),
    ("libavformat.so.61", "avformat"),
]
FORBIDDEN_FLAGS = ("--enable-gpl", "--enable-nonfree")


def query(handle, name):
    fn = getattr(handle, name)
    fn.restype = ctypes.c_char_p
    return fn().decode()


def main(lib_dir):
    failed = False
    lines = []
    configurations = set()
    for filename, prefix in LIBRARIES:
        # Lazy binding, because the OpenSSL and VA-API stubs resolve their
        # real libraries only when first called.
        handle = ctypes.CDLL(os.path.join(lib_dir, filename), mode=os.RTLD_LAZY | os.RTLD_GLOBAL)
        license_text = query(handle, prefix + "_license")
        configuration = query(handle, prefix + "_configuration")
        configurations.add(configuration)
        lines.append(f"  {filename}: {license_text}")
        if not license_text.startswith("LGPL") or any(f in configuration.split() for f in FORBIDDEN_FLAGS):
            failed = True
    avutil = ctypes.CDLL(os.path.join(lib_dir, "libavutil.so.59"), mode=os.RTLD_LAZY | os.RTLD_GLOBAL)
    print(f"FFmpeg version: {query(avutil, 'av_version_info')}")
    print("Bundled FFmpeg libraries, as reported by the libraries themselves:")
    print("\n".join(lines))
    for configuration in sorted(configurations):
        print(f"  configure flags: {configuration}")
    if failed:
        print("error: a bundled FFmpeg library is GPL or nonfree", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
