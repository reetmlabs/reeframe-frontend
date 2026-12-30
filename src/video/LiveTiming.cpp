// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveTiming.h"

#include <QElapsedTimer>
#include <QHash>
#include <QStringList>

Q_LOGGING_CATEGORY(lcLiveTiming, "reeframe.livetiming", QtInfoMsg)

namespace {

struct Start {
    qint64 beganMs = 0;
    qint64 lastMs = 0;
};

QHash<QString, Start>& starts() {
    static QHash<QString, Start> map;
    return map;
}

QHash<QString, QString>& keysByUrl() {
    static QHash<QString, QString> map;
    return map;
}

QStringList& recent() {
    static QStringList lines;
    return lines;
}

void log(const QString& key, Start& start, const QString& step, qint64 atMs) {
    const qint64 total = atMs - start.beganMs;
    const qint64 delta = atMs - start.lastMs;
    start.lastMs = atMs;
    qCInfo(lcLiveTiming).noquote() << key << QStringLiteral("+%1 ms").arg(total) << step
                                   << QStringLiteral("(+%1)").arg(delta);
    recent().append(QStringLiteral("%1 %2 +%3").arg(key, step).arg(total));
    if (recent().size() > 50)
        recent().removeFirst();
}

} // namespace

namespace LiveTiming {

qint64 nowMs() {
    static QElapsedTimer clock = [] {
        QElapsedTimer t;
        t.start();
        return t;
    }();
    return clock.elapsed();
}

void begin(const QString& key, const QString& step) {
    if (key.isEmpty())
        return;
    const qint64 now = nowMs();
    Start& start = starts()[key];
    start = {now, now};
    log(key, start, step, now);
}

void mark(const QString& key, const QString& step) {
    auto it = starts().find(key);
    if (it != starts().end())
        log(key, *it, step, nowMs());
}

void bindUrl(const QString& url, const QString& key) {
    if (!url.isEmpty() && starts().contains(key))
        keysByUrl().insert(url, key);
}

void markUrl(const QString& url, const QString& step, qint64 atMs) {
    const QString key = keysByUrl().value(url);
    auto it = starts().find(key);
    if (it != starts().end())
        log(key, *it, step, atMs < 0 ? nowMs() : atMs);
}

void finishUrl(const QString& url, const QString& step, qint64 atMs) {
    markUrl(url, step, atMs);
    starts().remove(keysByUrl().take(url));
}

QStringList recentForTest() { return recent(); }

} // namespace LiveTiming
