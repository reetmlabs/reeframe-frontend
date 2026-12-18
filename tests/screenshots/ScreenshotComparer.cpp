// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ScreenshotComparer.h"

#include <QDir>
#include <QPainter>
#include <QQuickItem>
#include <QQuickWindow>
#include <cstdlib>

ScreenshotComparer::ScreenshotComparer(const QString& baselineDir, const QString& outputDir,
                                       bool update, QObject* parent)
    : QObject(parent), m_baselineDir(baselineDir), m_outputDir(outputDir), m_update(update) {}

bool ScreenshotComparer::matches(QQuickItem* item, const QString& name,
                                 const QVariantList& masks) {
    if (!item || !item->window())
        return fail(QStringLiteral("%1: the item is not in a window").arg(name));

    QQuickWindow* window = item->window();
    const qreal ratio = window->effectiveDevicePixelRatio();
    const QRectF area = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
    QImage actual = window->grabWindow()
                        .copy(QRectF(area.topLeft() * ratio, area.size() * ratio).toRect())
                        .convertToFormat(QImage::Format_RGB32);
    {
        // Masked areas, such as a clock, are painted over in both images.
        QPainter painter(&actual);
        for (const QVariant& value : masks) {
            auto* mask = value.value<QQuickItem*>();
            if (!mask || !mask->isVisible())
                continue;
            const QRectF r = mask->mapRectToScene(QRectF(0, 0, mask->width(), mask->height()));
            painter.fillRect(QRectF((r.topLeft() - area.topLeft()) * ratio, r.size() * ratio),
                             Qt::magenta);
        }
    }

    const QString baselinePath = m_baselineDir + "/" + name + ".png";
    if (m_update) {
        QDir().mkpath(m_baselineDir);
        if (!actual.save(baselinePath))
            return fail(QStringLiteral("%1: can't write %2").arg(name, baselinePath));
        m_lastMessage.clear();
        return true;
    }

    const QImage baseline = QImage(baselinePath).convertToFormat(QImage::Format_RGB32);
    if (baseline.isNull()) {
        writeOutput("actual", name, actual);
        return fail(QStringLiteral("%1: no baseline at %2. Run with REEFRAME_UPDATE_SCREENSHOTS=1 "
                                   "to create it.")
                        .arg(name, baselinePath));
    }
    if (baseline.size() != actual.size()) {
        writeOutput("actual", name, actual);
        return fail(QStringLiteral("%1: the screen is %2x%3, the baseline %4x%5")
                        .arg(name)
                        .arg(actual.width())
                        .arg(actual.height())
                        .arg(baseline.width())
                        .arg(baseline.height()));
    }

    QImage diff = baseline.convertToFormat(QImage::Format_Grayscale8).convertToFormat(
        QImage::Format_RGB32);
    qint64 different = 0;
    for (int y = 0; y < actual.height(); ++y) {
        const auto* a = reinterpret_cast<const QRgb*>(actual.constScanLine(y));
        const auto* b = reinterpret_cast<const QRgb*>(baseline.constScanLine(y));
        auto* d = reinterpret_cast<QRgb*>(diff.scanLine(y));
        for (int x = 0; x < actual.width(); ++x) {
            const int delta = std::max({std::abs(qRed(a[x]) - qRed(b[x])),
                                        std::abs(qGreen(a[x]) - qGreen(b[x])),
                                        std::abs(qBlue(a[x]) - qBlue(b[x]))});
            if (delta > kChannelTolerance) {
                ++different;
                d[x] = qRgb(255, 0, 0);
            } else {
                d[x] = qRgb(qGray(d[x]) / 3, qGray(d[x]) / 3, qGray(d[x]) / 3);
            }
        }
    }
    const qint64 total = qint64(actual.width()) * actual.height();
    if (different > total * kMaxDifferentShare) {
        writeOutput("actual", name, actual);
        writeOutput("diff", name, diff);
        return fail(QStringLiteral("%1: %2 of %3 pixels differ from the baseline (%4%). See %5.")
                        .arg(name)
                        .arg(different)
                        .arg(total)
                        .arg(100.0 * different / total, 0, 'f', 2)
                        .arg(m_outputDir));
    }
    m_lastMessage.clear();
    return true;
}

bool ScreenshotComparer::fail(const QString& message) {
    m_lastMessage = message;
    return false;
}

void ScreenshotComparer::writeOutput(const QString& kind, const QString& name,
                                     const QImage& image) const {
    const QString dir = m_outputDir + "/" + kind;
    QDir().mkpath(dir);
    image.save(dir + "/" + name + ".png");
}
