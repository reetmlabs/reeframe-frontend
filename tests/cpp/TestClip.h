// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

// Writes a short clip of size w x h at 10 frames a second, a keyframe every
// 5, with FFmpeg's own MPEG-4 encoder, so tests can decode video without a
// camera or a fixture file. MPEG-TS, or MP4 when path ends in .mp4.
bool writeClip(const QString& path, int w, int h, int frames);
