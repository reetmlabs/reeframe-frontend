// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QLoggingCategory>
#include <QString>

// How long a tile takes from the drop to its first frame, step by step:
//   reeframe.livetiming: Front Door +0 ms drop
//   reeframe.livetiming: Front Door +12 ms start request (+12)
//   ...
// Steps are keyed by camera key (see CameraKey.h) until the restream URL is
// known, then by that URL. Info output is on by default; turn it off with
// QT_LOGGING_RULES="reeframe.livetiming.info=false".
Q_DECLARE_LOGGING_CATEGORY(lcLiveTiming)

namespace LiveTiming {

// Milliseconds on the clock every step uses.
qint64 nowMs();
// Starts timing a camera's live start, e.g. when it is dropped on a tile.
void begin(const QString& key, const QString& step);
// A step of a live start that has begun; ignored otherwise.
void mark(const QString& key, const QString& step);
// From here on, steps on url belong to key's live start.
void bindUrl(const QString& url, const QString& key);
// A step of the live start bound to url, at atMs (nowMs() when negative).
void markUrl(const QString& url, const QString& step, qint64 atMs = -1);
// The last step: logs it and forgets the live start.
void finishUrl(const QString& url, const QString& step, qint64 atMs = -1);
// Steps logged so far, oldest first, for tests: "key step +total".
QStringList recentForTest();

} // namespace LiveTiming
