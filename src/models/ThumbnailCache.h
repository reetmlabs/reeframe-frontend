// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QtQml/qqmlregistration.h>
#include <QObject>
#include <QPointer>
#include <QString>

class SiteManager;

// The last picture of each camera, shown while its live video connects.
// Kept per site and camera: cameraId is a camera key (see CameraKey.h).
class ThumbnailCache : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
  // QML's ThumbnailCache singleton is the instance main() created.
  static ThumbnailCache* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ThumbnailCache>::get(); }

    explicit ThumbnailCache(SiteManager* sites, QObject* parent = nullptr);

    Q_INVOKABLE QString thumbnailPath(const QString& cameraId) const;
    Q_INVOKABLE bool hasThumbnail(const QString& cameraId) const;
    Q_INVOKABLE void notifyUpdated(const QString& cameraId);

signals:
    void thumbnailUpdated(const QString& cameraId);

private:
    QString m_dir;
    QPointer<SiteManager> m_sites;
};
