// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

// Lets a CameraTile's already-open IVideoSink be borrowed by FullCameraView
// instead of opening a second, independent connection to the same restream.
// FullCameraView calls notifyReleased() on destruction so the tile can
// reclaim the display.
class VideoSinkRegistry : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
  public:
    // QML's VideoSinkRegistry singleton is the instance main() created.
    static VideoSinkRegistry* create(QQmlEngine*, QJSEngine*) { return QmlInstance<VideoSinkRegistry>::get(); }

    // No default: QML would then make its own instance instead of create().
    explicit VideoSinkRegistry(QObject* parent);

    Q_INVOKABLE void registerSink(const QString& cameraId, QObject* sink);
    Q_INVOKABLE void unregisterSink(const QString& cameraId, QObject* sink);
    Q_INVOKABLE QObject* sinkFor(const QString& cameraId) const;
    Q_INVOKABLE void notifyReleased(const QString& cameraId);
    // How many video sinks are open, i.e. streams on screen in every
    // window. A camera shown twice counts twice; sinkFor gives the latest.
    int count() const;

  signals:
    void released(const QString& cameraId);
    void countChanged();

  private:
    QHash<QString, QList<QPointer<QObject>>> m_sinks;
};
