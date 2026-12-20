// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "IconProvider.h"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

IconProvider::IconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

bool IconProvider::parseId(const QString& id, QString* path, QColor* color) {
    const qsizetype at = id.lastIndexOf(QLatin1Char('@'));
    if (at <= 0)
        return false;
    const QString hex = id.mid(at + 1);
    if (hex.size() != 6 && hex.size() != 8)
        return false;
    QColor c(QLatin1Char('#') + hex);
    if (!c.isValid())
        return false;
    *path = id.left(at);
    *color = c;
    return true;
}

QImage IconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QSize target = requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize
                                                                             : QSize(24, 24);
    if (size)
        *size = target;

    const QString key = id + QLatin1Char('/') + QString::number(target.width()) +
                        QLatin1Char('x') + QString::number(target.height());
    {
        QMutexLocker lock(&m_mutex);
        const auto it = m_cache.constFind(key);
        if (it != m_cache.constEnd())
            return *it;
    }

    QImage image(target, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QString path;
    QColor color;
    if (parseId(id, &path, &color)) {
        QFile file(QLatin1Char(':') + (path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path));
        if (file.open(QIODevice::ReadOnly)) {
            QByteArray svg = file.readAll();
            // Tabler icons paint with currentColor; the alpha goes on the painter.
            svg.replace("currentColor", QColor(color.rgb()).name().toLatin1());
            QSvgRenderer renderer(svg);
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setOpacity(color.alphaF());
            renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(target)));
        }
    }

    QMutexLocker lock(&m_mutex);
    m_cache.insert(key, image);
    return image;
}
