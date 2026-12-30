// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

// How the app names one camera across sites. Camera ids repeat from site to
// site, so a camera of a site other than the active one is "siteId/cameraId";
// a camera of the active site keeps its bare id. Recordings, snapshots,
// camera actions and the timeline all take this key and reach the camera
// through its own site's session.
namespace CameraKey {

struct Parts {
    // Empty: the active site.
    QString siteId;
    QString cameraId;
};

// A camera id never holds '/', since it is a path segment of the site's API.
inline Parts split(const QString& key) {
    const int slash = key.lastIndexOf(QLatin1Char('/'));
    if (slash < 0)
        return {QString(), key};
    return {key.left(slash), key.mid(slash + 1)};
}

inline QString make(const QString& siteId, const QString& cameraId, const QString& activeSiteId) {
    if (siteId.isEmpty() || siteId == activeSiteId || cameraId.isEmpty())
        return cameraId;
    return siteId + QLatin1Char('/') + cameraId;
}

// The site a key's camera is on, the active site for a bare id.
inline QString siteOf(const QString& key, const QString& activeSiteId) {
    const QString site = split(key).siteId;
    return site.isEmpty() ? activeSiteId : site;
}

}  // namespace CameraKey
