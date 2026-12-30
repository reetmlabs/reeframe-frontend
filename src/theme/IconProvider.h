// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QMutex>
#include <QQuickImageProvider>

// Serves the bundled SVG icons in one color as "image://icon/<path>@<hex>",
// for example "image://icon/tb/x.svg@e8e9eb". Each icon is drawn once per
// color and size and then kept, so icons cost no shader and no redraw.
class IconProvider : public QQuickImageProvider {
  public:
    IconProvider();
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

    // Splits an id into the resource path and the color. Returns false if
    // the id has no valid color.
    static bool parseId(const QString& id, QString* path, QColor* color);

  private:
    QMutex m_mutex;
    QHash<QString, QImage> m_cache;
};
