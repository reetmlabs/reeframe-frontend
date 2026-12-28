// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CommandCatalog.h"

#include "CommandRegistry.h"

#include <QCoreApplication>

namespace {

QString tr(const char* text) { return QCoreApplication::translate("Commands", text); }

struct Builder {
    CommandRegistry* registry;
    QString scope;
    QString group;

    void add(const char* id, const char* text, const char* icon,
             std::initializer_list<QKeySequence> keys = {}, bool checkable = false) {
        Command c;
        c.id = QLatin1String(id);
        c.text = tr(text);
        c.icon = QLatin1String(icon);
        c.scope = scope;
        c.group = group;
        c.keys = keys;
        c.checkable = checkable;
        registry->add(c);
    }
};

} // namespace

void addDefaultCommands(CommandRegistry* registry) {
    Builder global{registry, {}, tr("Global")};
    global.add("search.open", "Search everything", "search", {QKeySequence(Qt::CTRL | Qt::Key_K)});
    registry->setSheetKeys(QStringLiteral("search.open"),
                           {CommandRegistry::keyCaps(QKeySequence(Qt::CTRL | Qt::Key_K)),
                            {tr("Shift"), tr("Shift")}});
    global.add("settings.open", "Settings", "settings", {QKeySequence(Qt::CTRL | Qt::Key_Comma)});
    global.add("shortcuts.open", "Keyboard shortcuts", "keyboard", {QKeySequence(Qt::Key_F1)});
    global.add("area.live", "Go to Live", "layout-grid", {QKeySequence(Qt::CTRL | Qt::Key_1)});
    global.add("area.search", "Go to Search", "history", {QKeySequence(Qt::CTRL | Qt::Key_2)});
    global.add("area.events", "Go to Events", "bell", {QKeySequence(Qt::CTRL | Qt::Key_3)});
    global.add("alerts.open", "Show events that need attention", "bell", {});
    global.add("jobs.open", "Show exports", "download", {});
    global.add("area.cameras", "Go to Cameras", "video", {QKeySequence(Qt::CTRL | Qt::Key_4)});
    global.add("area.automation", "Go to Automation", "route", {QKeySequence(Qt::CTRL | Qt::Key_5)});
    global.add("area.sites", "Go to Sites", "world", {QKeySequence(Qt::CTRL | Qt::Key_6)});
    global.add("area.users", "Go to Users and roles", "users", {QKeySequence(Qt::CTRL | Qt::Key_7)});
    global.add("area.audit", "Go to Audit", "shield-check", {QKeySequence(Qt::CTRL | Qt::Key_8)});
    global.add("area.health", "Go to System health", "activity", {QKeySequence(Qt::CTRL | Qt::Key_9)});
    global.add("view.sidePanel", "Side panel", "layout-sidebar-left-collapse",
               {QKeySequence(Qt::CTRL | Qt::Key_B)}, true);
    global.add("view.inspector", "Inspector", "layout-sidebar-right",
               {QKeySequence(Qt::CTRL | Qt::Key_I)}, true);
    global.add("view.timeline", "Timeline", "timeline", {QKeySequence(Qt::CTRL | Qt::Key_T)}, true);
    global.add("site.pick", "Switch site", "world", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O)});
    global.add("view.fullScreen", "Full screen", "maximize", {QKeySequence(Qt::Key_F11)}, true);

    Builder live{registry, QStringLiteral("live"), tr("Live")};
    static const char* const profileIds[] = {"profile.load1", "profile.load2", "profile.load3",
                                             "profile.load4", "profile.load5", "profile.load6",
                                             "profile.load7", "profile.load8", "profile.load9"};
    for (int i = 0; i < 9; ++i) {
        Command c;
        c.id = QLatin1String(profileIds[i]);
        c.text = tr("Load profile %1").arg(i + 1);
        c.icon = QStringLiteral("layout-grid");
        c.scope = live.scope;
        c.group = live.group;
        c.keys = {QKeySequence(Qt::Key(Qt::Key_1 + i))};
        // One row stands for all nine.
        c.inSheet = i == 0;
        if (i == 0) {
            c.sheetText = tr("Load profile 1 to 9");
            c.sheetKeys = {{QStringLiteral("1"), QStringLiteral("…"), QStringLiteral("9")}};
        }
        registry->add(c);
    }
    live.add("tiles.selectAll", "Select all tiles", "select-all", {QKeySequence(Qt::CTRL | Qt::Key_A)});
    live.add("tile.enlarge", "Enlarge or restore", "arrows-maximize",
             {QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});
    registry->setSheetKeys(QStringLiteral("tile.enlarge"), {{tr("Enter")}});
    live.add("tile.snapshot", "Snapshot", "camera", {QKeySequence(Qt::Key_S)});
    live.add("tile.record", "Start or stop recording", "player-record", {QKeySequence(Qt::Key_R)});
    live.add("tile.live", "Go live", "broadcast", {QKeySequence(Qt::Key_L)});
    live.add("layout.edit", "Edit layout", "arrows-move", {QKeySequence(Qt::Key_E)}, true);
    live.add("layout.grid", "Grid template", "layout-grid", {QKeySequence(Qt::Key_G)});
    live.add("layout.save", "Save profile", "device-floppy", {QKeySequence(Qt::CTRL | Qt::Key_S)});
    live.add("layout.saveAs", "Save profile as", "device-floppy",
             {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)});
    live.add("matrix.float", "Float or dock this matrix", "app-window",
             {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_D)});
    live.add("matrix.new", "New floating matrix", "app-window",
             {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N)});
    live.add("matrix.remove", "Remove matrix", "trash", {});
    live.add("tile.window", "Open in new window", "external-link", {});
    live.add("tile.remove", "Remove from layout", "x", {QKeySequence(Qt::Key_Delete)});
    live.add("layout.sites", "Sites in this layout", "world", {});

    Builder timeline{registry, QStringLiteral("timeline"), tr("Timeline")};
    timeline.add("playback.toggle", "Play or pause", "player-play", {QKeySequence(Qt::Key_Space)});
    timeline.add("frame.back", "One frame back", "player-track-prev", {QKeySequence(Qt::Key_Comma)});
    timeline.add("frame.forward", "One frame forward", "player-track-next", {QKeySequence(Qt::Key_Period)});
    timeline.add("seek.back", "Jump back", "rewind-backward-10", {QKeySequence(Qt::SHIFT | Qt::Key_Left)});
    timeline.add("seek.forward", "Jump forward", "rewind-forward-10", {QKeySequence(Qt::SHIFT | Qt::Key_Right)});
    timeline.add("event.previous", "Previous event", "player-skip-back", {QKeySequence(Qt::CTRL | Qt::Key_Left)});
    timeline.add("event.next", "Next event", "player-skip-forward", {QKeySequence(Qt::CTRL | Qt::Key_Right)});
    timeline.add("speed.slower", "Slower", "minus", {QKeySequence(Qt::Key_BracketLeft)});
    timeline.add("speed.faster", "Faster", "plus", {QKeySequence(Qt::Key_BracketRight)});
    timeline.add("time.jump", "Jump to time", "calendar", {QKeySequence(Qt::Key_T)});
    timeline.add("mark.in", "Mark in", "arrow-bar-right", {QKeySequence(Qt::Key_I)});
    timeline.add("mark.out", "Mark out", "arrow-bar-left", {QKeySequence(Qt::Key_O)});
    timeline.add("clip.export", "Export clip", "download", {QKeySequence(Qt::CTRL | Qt::Key_E)});

    Builder list{registry, QStringLiteral("list"), tr("Setup lists")};
    list.add("item.add", "Add", "plus", {QKeySequence(Qt::CTRL | Qt::Key_N)});
    list.add("list.filter", "Filter", "filter", {QKeySequence(Qt::CTRL | Qt::Key_F)});
    list.add("item.rename", "Rename", "pencil", {QKeySequence(Qt::Key_F2)});
    list.add("item.delete", "Delete", "trash", {QKeySequence(Qt::Key_Delete)});
    list.add("item.open", "Open in inspector", "layout-sidebar-right",
             {QKeySequence(Qt::Key_Return), QKeySequence(Qt::Key_Enter)});

    Builder editor{registry, QStringLiteral("editor"), tr("Pipeline editor")};
    editor.add("editor.save", "Save pipeline", "device-floppy", {QKeySequence(Qt::CTRL | Qt::Key_S)});
    editor.add("editor.undo", "Undo", "arrow-back-up", {QKeySequence(Qt::CTRL | Qt::Key_Z)});
    editor.add("editor.redo", "Redo", "arrow-forward-up", {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)});
    editor.add("node.delete", "Delete node", "trash", {QKeySequence(Qt::Key_Delete)});
    editor.add("node.duplicate", "Duplicate node", "copy", {QKeySequence(Qt::CTRL | Qt::Key_D)});
    editor.add("zoom.in", "Zoom in", "zoom-in", {QKeySequence(Qt::Key_Plus), QKeySequence(Qt::Key_Equal)});
    editor.add("zoom.out", "Zoom out", "zoom-out", {QKeySequence(Qt::Key_Minus)});
    editor.add("zoom.fit", "Fit to window", "zoom-reset", {QKeySequence(Qt::CTRL | Qt::Key_0)});
}
