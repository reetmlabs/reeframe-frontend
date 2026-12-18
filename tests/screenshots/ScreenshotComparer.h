// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QImage>
#include <QObject>
#include <QString>
#include <QVariantList>

class QQuickItem;

// Compares what an item shows on screen with a PNG baseline. A pixel counts
// as different when one of its channels differs by more than a small amount,
// and a screen matches while few enough pixels differ. With update mode on,
// it writes the baseline instead.
class ScreenshotComparer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString lastMessage READ lastMessage)
  public:
    ScreenshotComparer(const QString& baselineDir, const QString& outputDir, bool update,
                       QObject* parent = nullptr);

    // Grabs item's area of its window, with each item in masks painted over,
    // and compares it with the baseline called name. On a mismatch it writes
    // the new image to <output>/actual and a diff image to <output>/diff.
    Q_INVOKABLE bool matches(QQuickItem* item, const QString& name,
                             const QVariantList& masks = {});
    QString lastMessage() const { return m_lastMessage; }

    // Pixels whose channels all stay within this distance count as equal.
    static constexpr int kChannelTolerance = 40;
    // A screen still matches with up to this share of its pixels different.
    static constexpr double kMaxDifferentShare = 0.002;

  private:
    bool fail(const QString& message);
    void writeOutput(const QString& kind, const QString& name, const QImage& image) const;

    QString m_baselineDir;
    QString m_outputDir;
    bool m_update;
    QString m_lastMessage;
};
