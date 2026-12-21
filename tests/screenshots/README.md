<!--
SPDX-FileCopyrightText: 2026 Reeframe contributors
SPDX-License-Identifier: Apache-2.0
-->

# Screenshot comparison

`tst_Screens.qml` renders ten key screens with fixed data, each in the dark
and the light theme, and compares them with the PNGs in `baselines/`:

- login
- matrix
- camera panel
- add camera dialog
- recordings panel
- pipeline list
- pipeline editor
- run detail
- settings
- sources

A screen matches while at most 0.2% of its pixels differ by more than a small
amount per color channel, which absorbs antialiasing noise. Areas that show
the current date are painted over.

To render the same everywhere, the screens use the DejaVu Sans font, UTC,
software OpenGL from Mesa (llvmpipe) and a virtual X display, whatever the
machine has.

## Running

```sh
cmake --build build --target reeframe-fe-screenshots
tests/screenshots/run.sh build
```

It needs Xvfb, Mesa and the font (Debian/Ubuntu: `xvfb libgl1-mesa-dri
fonts-dejavu-core`). A failing screen leaves its new image in
`build/screenshot-output/actual` and the differing pixels in red in
`build/screenshot-output/diff`.

## Updating the baselines

When a change to the look is intended, take the new screens as baselines in
one of two ways:

- From CI: a failing run uploads the `screenshots` artifact. Run
  `tests/screenshots/accept-ci.sh <run-id>`, review the images with
  `git diff`, and commit them. This is the safer way, since CI renders with
  the same Qt and Mesa as the baselines were made with.
- Locally: `tests/screenshots/run.sh build --update` rewrites every baseline.
  A different Qt or Mesa version can shift text by a pixel, so check that
  CI still passes afterwards.

To add a screen, add a test function that builds it and calls
`compareInThemes()`, then create its baselines with `--update`.
