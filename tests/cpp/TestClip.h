// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

// Writes a short MPEG-TS clip of size w x h with FFmpeg's own MPEG-4
// encoder, so tests can decode video without a camera or a fixture file.
bool writeClip(const QString& path, int w, int h, int frames);
