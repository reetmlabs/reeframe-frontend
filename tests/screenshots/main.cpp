// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QtQml/qqmlextensionplugin.h>
#include <QtQuickTest/quicktest.h>

#include "ScreenshotComparer.h"
#include "TestSetup.h"

Q_IMPORT_QML_PLUGIN(ReeframePlugin)

namespace {

const char* const kFontFamily = "DejaVu Sans";

// TestSetup plus what makes a screen render the same on every machine: one
// font, no cursor blinking, and the comparer the tests call.
class ScreenshotSetup : public TestSetup {
    Q_OBJECT
  public slots:
    void qmlEngineAvailable(QQmlEngine* engine) {
        TestSetup::qmlEngineAvailable(engine);
        if (!QFontDatabase::families().contains(kFontFamily))
            qFatal("The screenshot tests need the %s font (Debian/Ubuntu: fonts-dejavu-core).",
                   kFontFamily);
        QFont font(kFontFamily);
        font.setHintingPreference(QFont::PreferNoHinting);
        QGuiApplication::setFont(font);
        QGuiApplication::styleHints()->setCursorFlashTime(0);

        const QString output = qEnvironmentVariable("REEFRAME_SCREENSHOT_OUTPUT",
                                                    QStringLiteral(SCREENSHOT_OUTPUT_DIR));
        const bool update = qEnvironmentVariableIntValue("REEFRAME_UPDATE_SCREENSHOTS") == 1;
        auto* comparer = new ScreenshotComparer(QStringLiteral(SCREENSHOT_BASELINE_DIR), output,
                                                update, this);
        engine->rootContext()->setContextProperty("Screenshots", comparer);
    }
};

} // namespace

int main(int argc, char** argv) {
    // Settings and the app database go to a fresh directory, and times and
    // rendering are fixed, before Qt reads any of them.
    QTemporaryDir home;
    qputenv("XDG_DATA_HOME", home.filePath("data").toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath("config").toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath("cache").toUtf8());
    qputenv("TZ", "UTC");
    qputenv("LANG", "C.UTF-8");
    qputenv("LANGUAGE", "en");
    // OpenGL, since the icons are drawn with MultiEffect shaders. Without a
    // GPU, Mesa renders it in software (llvmpipe).
    qputenv("QSG_RHI_BACKEND", "opengl");
    qputenv("QT_FONT_DPI", "96");
    qputenv("QT_SCALE_FACTOR", "1");

    ScreenshotSetup setup;
    return quick_test_main_with_setup(argc, argv, "reeframe_fe_screenshots",
                                      SCREENSHOT_SOURCE_DIR, &setup);
}

#include "main.moc"
