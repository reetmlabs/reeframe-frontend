// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "IconProvider.h"

#include <QGuiApplication>
#include <QTest>

class TestIconProvider : public QObject {
    Q_OBJECT

  private slots:
    void parsesPathAndColor() {
        QString path;
        QColor color;
        QVERIFY(IconProvider::parseId(QStringLiteral("tb/x.svg@e5484d"), &path, &color));
        QCOMPARE(path, QStringLiteral("tb/x.svg"));
        QCOMPARE(color, QColor("#e5484d"));
        QVERIFY(IconProvider::parseId(QStringLiteral("tb/x.svg@80e5484d"), &path, &color));
        QCOMPARE(color.alpha(), 0x80);
    }

    void rejectsIdsWithoutColor() {
        QString path;
        QColor color;
        QVERIFY(!IconProvider::parseId(QStringLiteral("tb/x.svg"), &path, &color));
        QVERIFY(!IconProvider::parseId(QStringLiteral("tb/x.svg@red"), &path, &color));
    }

    void drawsTheIconInItsColor() {
        IconProvider provider;
        QSize size;
        const QImage image = provider.requestImage(QStringLiteral("tb/x.svg@ff0000"), &size, QSize(32, 32));
        QCOMPARE(size, QSize(32, 32));
        QCOMPARE(image.size(), QSize(32, 32));
        bool sawRed = false;
        for (int y = 0; y < image.height() && !sawRed; ++y)
            for (int x = 0; x < image.width() && !sawRed; ++x) {
                const QColor c = image.pixelColor(x, y);
                sawRed = c.alpha() > 200 && c.red() > 200 && c.green() < 40;
            }
        QVERIFY(sawRed);
    }

    void unknownIconIsTransparent() {
        IconProvider provider;
        QSize size;
        const QImage image = provider.requestImage(QStringLiteral("tb/none.svg@ff0000"), &size, QSize(16, 16));
        QCOMPARE(image.pixelColor(8, 8).alpha(), 0);
    }
};

QTEST_MAIN(TestIconProvider)
#include "tst_IconProvider.moc"
