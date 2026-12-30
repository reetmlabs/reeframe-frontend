// SPDX-FileCopyrightText: 2026 Mohammad Armoun
// SPDX-License-Identifier: Apache-2.0

#include "ThumbnailCache.h"
#include "CameraKey.h"
#include "SiteManager.h"
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QUrl>

ThumbnailCache::ThumbnailCache(SiteManager* sites, QObject* parent)
    : QObject(parent), m_sites(sites)
{
    m_dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/thumbnails";
    QDir().mkpath(m_dir);
}

QString ThumbnailCache::thumbnailPath(const QString& cameraId) const {
    const CameraKey::Parts parts = CameraKey::split(cameraId);
    if (parts.cameraId.isEmpty())
        return {};
    const QString site = parts.siteId.isEmpty() && m_sites ? m_sites->activeSiteId() : parts.siteId;
    if (site.isEmpty())
        return m_dir + "/" + parts.cameraId + ".jpg";
    // One folder per site: camera ids repeat across sites.
    const QString dir = m_dir + "/" + QString::fromLatin1(QUrl::toPercentEncoding(site));
    QDir().mkpath(dir);
    return dir + "/" + parts.cameraId + ".jpg";
}

bool ThumbnailCache::hasThumbnail(const QString& cameraId) const {
    return !cameraId.isEmpty() && QFile::exists(thumbnailPath(cameraId));
}

void ThumbnailCache::notifyUpdated(const QString& cameraId) {
    emit thumbnailUpdated(cameraId);
}
