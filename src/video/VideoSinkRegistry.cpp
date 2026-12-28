// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "VideoSinkRegistry.h"

VideoSinkRegistry::VideoSinkRegistry(QObject* parent) : QObject(parent) {}

void VideoSinkRegistry::registerSink(const QString& cameraId, QObject* sink) {
    if (cameraId.isEmpty() || !sink)
        return;
    QList<QPointer<QObject>>& list = m_sinks[cameraId];
    if (list.contains(sink))
        return;
    list.append(sink);
    emit countChanged();
}

int VideoSinkRegistry::count() const {
    int n = 0;
    for (const auto& list : m_sinks)
        n += int(list.size());
    return n;
}

void VideoSinkRegistry::unregisterSink(const QString& cameraId, QObject* sink) {
    auto it = m_sinks.find(cameraId);
    if (it == m_sinks.end() || !it->removeAll(sink))
        return;
    if (it->isEmpty())
        m_sinks.erase(it);
    emit countChanged();
}

QObject* VideoSinkRegistry::sinkFor(const QString& cameraId) const {
    const auto list = m_sinks.value(cameraId);
    for (auto it = list.crbegin(); it != list.crend(); ++it)
        if (*it)
            return *it;
    return nullptr;
}

void VideoSinkRegistry::notifyReleased(const QString& cameraId) {
    emit released(cameraId);
}
