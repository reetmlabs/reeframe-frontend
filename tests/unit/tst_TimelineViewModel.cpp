// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "AppDatabase.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "CommandCatalog.h"
#include "CommandRegistry.h"
#include "CoordinatorManager.h"
#include "FakeBackendServer.h"
#include "SiteManager.h"
#include "TimelineController.h"
#include "TimelineViewModel.h"
#include "TileLayoutModel.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimeZone>
#include <QRestReply>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>

using Span = TimelineViewModel::Span;
using Event = TimelineViewModel::Event;

// The timeline bar's window, scale, coverage, markers and transport, alone
// and against the fake backend's recordings and events.
class TestTimelineViewModel : public QObject {
    Q_OBJECT

    static constexpr qint64 kMin = 60 * 1000;
    static constexpr qint64 kHour = 60 * kMin;

    AppDatabase* m_db = nullptr;
    CoordinatorManager* m_coordinators = nullptr;
    SiteManager* m_sites = nullptr;
    CameraModel* m_cameras = nullptr;
    CommandRegistry* m_commands = nullptr;
    TimelineController* m_controller = nullptr;
    TimelineViewModel* m_vm = nullptr;
    QString m_siteId;

    static qint64 local(int h, int m, int s = 0) {
        return QDateTime(QDate(2026, 12, 18), QTime(h, m, s)).toMSecsSinceEpoch();
    }
    qint64 instantMs() const {
        return QDateTime::fromString(m_controller->currentInstant(), Qt::ISODateWithMs)
            .toMSecsSinceEpoch();
    }

  private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setApplicationName(QStringLiteral("Reeframe VMS Timeline Tests"));
        m_db = new AppDatabase(this);
        m_coordinators = new CoordinatorManager(m_db, this);
        m_sites = new SiteManager(m_db, m_coordinators, this);
        m_cameras = new CameraModel(m_sites, this);
        m_commands = new CommandRegistry(this);
        addDefaultCommands(m_commands);
        m_commands->setActiveScopes({"live", "timeline"});
    }

    void init() {
        m_controller = new TimelineController(this);
        m_vm = new TimelineViewModel(m_controller, m_sites, m_cameras, m_commands, this);
        m_vm->setScaleWidth(1000);
    }
    void cleanup() {
        delete m_vm;
        delete m_controller;
    }

    // ------------------------------------------------------------ pure parts

    void spansMerge() {
        const auto merged = TimelineViewModel::mergeSpans(
            {{50, 60}, {0, 10}, {10, 20}, {15, 30}, {40, 40}, {70, 65}});
        QCOMPARE(merged, (QList<Span>{{0, 30}, {50, 60}}));
        QVERIFY(TimelineViewModel::mergeSpans({}).isEmpty());
    }

    void ticksFallOnRoundTimes() {
        // Three hours over 500 px: a labelled tick every 30 min, a short
        // one every 5 min, as in the mockup.
        const auto ticks = TimelineViewModel::ticksFor(local(11, 57), local(14, 57), 500);
        QStringList labels;
        int minors = 0;
        for (const auto& t : ticks) {
            if (t.major)
                labels << t.label;
            else
                ++minors;
            QCOMPARE((t.at - local(0, 0)) % (5 * kMin), 0);
        }
        QCOMPARE(labels, (QStringList{"12:00", "12:30", "13:00", "13:30", "14:00", "14:30"}));
        QCOMPARE(minors, 30);
        // Days get the weekday at midnight; a minute window shows seconds.
        const auto day = TimelineViewModel::ticksFor(local(20, 0), local(20, 0) + 12 * kHour, 1000);
        QVERIFY(std::any_of(day.begin(), day.end(),
                            [](const auto& t) { return t.label == QStringLiteral("Sat 19"); }));
        const auto minute = TimelineViewModel::ticksFor(local(9, 0), local(9, 1), 1000);
        QCOMPARE(minute.first().label, QStringLiteral("09:00:00"));
        QVERIFY(TimelineViewModel::ticksFor(10, 5, 100).isEmpty());
    }

    void markersMergeWhenClose() {
        const qint64 a = local(12, 0);
        const QList<Event> events{{a + 10 * kMin, "motion_started", "c1"},
                                  {a + 10 * kMin + 10000, "tamper_detected", "c2"},
                                  {a + 90 * kMin, "scene_change", "c1"},
                                  {a - kMin, "motion_started", "c1"}};
        const auto markers = TimelineViewModel::mergeMarkers(events, a, a + 3 * kHour, 1000);
        QCOMPARE(markers.size(), 2);
        QCOMPARE(markers[0].count, 2);
        QCOMPARE(markers[0].tone, QStringLiteral("danger"));
        QCOMPARE(markers[0].at, a + 10 * kMin);
        QVERIFY(markers[0].name.startsWith("2 events, 12:10:00 to 12:10:10"));
        QCOMPARE(markers[1].tone, QStringLiteral("warning"));
        QCOMPARE(markers[1].name, QStringLiteral("Scene change at 13:30:00"));
        QVERIFY(qAbs(markers[1].x - 0.5) < 1e-9);
    }

    void typesHaveTonesAndLabels() {
        QCOMPARE(TimelineViewModel::toneFor("motion_started"), QStringLiteral("accent"));
        QCOMPARE(TimelineViewModel::toneFor("signal_lost"), QStringLiteral("danger"));
        QCOMPARE(TimelineViewModel::toneFor("pipeline_run_failed"), QStringLiteral("danger"));
        QCOMPARE(TimelineViewModel::toneFor("signal_restored"), QStringLiteral("ok"));
        QCOMPARE(TimelineViewModel::toneFor("line_crossing"), QStringLiteral("warning"));
        QCOMPARE(TimelineViewModel::labelFor("tamper_cleared"), QStringLiteral("Tamper cleared"));
        QCOMPARE(TimelineViewModel::speedLabel(0.25), QStringLiteral("¼×"));
        QCOMPARE(TimelineViewModel::speedLabel(16), QStringLiteral("16×"));
    }

    void recordedDaysComeFromTheDailySummary() {
        const auto rows = QJsonDocument::fromJson(R"([
            {"camera_id": "a", "date": "2026-12-20", "coverage_seconds": 60, "session_ranges": []},
            {"camera_id": "b", "date": "2026-12-20", "coverage_seconds": 10, "session_ranges": []},
            {"camera_id": "a", "date": "2026-12-19", "coverage_seconds": 0,
             "session_ranges": [{"start": "2026-12-19T10:00:00Z", "end": null}]},
            {"camera_id": "a", "date": "2026-12-18", "coverage_seconds": 0, "session_ranges": []},
            {"camera_id": "a", "date": "2026-12-17", "coverage_seconds": 90,
             "purged_by_retention": true}
        ])").array();
        QCOMPARE(TimelineViewModel::recordedDaysIn(rows),
                 (QStringList{"2026-12-19", "2026-12-20"}));
    }

    // ------------------------------------------------------------ window

    void liveKeepsNowNearTheRightEdge() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(14, 30)));
        QVERIFY(m_vm->live());
        QCOMPARE(m_vm->viewEnd() - m_vm->viewStart(), TimelineViewModel::kDefaultSpanMs);
        QVERIFY(qAbs(m_vm->playheadX() - 0.97) < 1e-6);
        QCOMPARE(m_vm->timeText(), QStringLiteral("14:30:00"));
        QCOMPARE(m_vm->subText(), QStringLiteral("Live · All cameras"));
        const qint64 start = m_vm->viewStart();
        // The window stays still while now moves to the edge, then turns.
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(14, 33)));
        m_vm->advanceForTest(250);
        QCOMPARE(m_vm->viewStart(), start);
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(14, 36)));
        m_vm->advanceForTest(250);
        QVERIFY(m_vm->viewStart() > start);
    }

    void wheelZoomsAroundThePointer() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        const qint64 anchor = local(12, 45);
        m_vm->zoomAt(0.25, 1);
        QCOMPARE(m_vm->viewEnd() - m_vm->viewStart(), qint64(3 * kHour / 1.25));
        QVERIFY(qAbs((m_vm->viewStart() + (m_vm->viewEnd() - m_vm->viewStart()) / 4) - anchor) < 2);
        for (int i = 0; i < 40; ++i)
            m_vm->zoomAt(0.5, 1);
        QCOMPARE(m_vm->viewEnd() - m_vm->viewStart(), TimelineViewModel::kMinSpanMs);
        for (int i = 0; i < 80; ++i)
            m_vm->zoomAt(0.5, -1);
        QCOMPARE(m_vm->viewEnd() - m_vm->viewStart(), TimelineViewModel::kMaxSpanMs);
        // Never far past now.
        QVERIFY(m_vm->viewEnd() <= local(18, 0) + TimelineViewModel::kMaxSpanMs / 10);
    }

    void dragPansAndClickSeeks() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        m_vm->pressAt(500);
        m_vm->moveTo(502);  // Under the drag threshold.
        QCOMPARE(m_vm->viewStart(), local(12, 0));
        m_vm->moveTo(600);
        m_vm->releaseAt(600);
        QCOMPARE(m_vm->viewStart(), local(12, 0) - 18 * kMin);
        QVERIFY(m_controller->isLive());
        m_vm->pressAt(250);
        m_vm->releaseAt(250);
        QVERIFY(!m_controller->isLive());
        QCOMPARE(instantMs(), local(12, 27));
        QCOMPARE(m_vm->timeText(), QStringLiteral("12:27:00"));
        QCOMPARE(m_vm->subText(), QStringLiteral("Playback · All cameras"));
        // Clicking at now goes live.
        m_vm->setWindowForTest(local(16, 0), local(18, 0) + kMin);
        m_vm->seekToX(1);
        QVERIFY(m_controller->isLive());
    }

    // ------------------------------------------------------------ transport

    void transportDrivesTheController() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        m_vm->setSelectedCameraIds({"cam-a"});
        QCOMPARE(m_vm->subText(), QStringLiteral("Live · 1 camera"));
        QVERIFY(!m_vm->canStepFrame());
        // Pausing live holds the picture.
        m_vm->togglePlay();
        QVERIFY(!m_controller->isLive());
        QVERIFY(!m_controller->isPlaying());
        QCOMPARE(m_controller->scopeCameraId(), QStringLiteral("cam-a"));
        QCOMPARE(m_vm->subText(), QStringLiteral("Paused · 1 camera"));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        m_vm->seekToX(0.5);
        QCOMPARE(instantMs(), local(13, 30));
        QVERIFY(!m_controller->isPlaying());
        m_vm->stepFrame(1);
        QCOMPARE(instantMs(), local(13, 30) + TimelineViewModel::kFrameMs);
        m_vm->stepFrame(-1);
        m_vm->stepFrame(-1);
        QCOMPARE(instantMs(), local(13, 30) - TimelineViewModel::kFrameMs);
        m_vm->togglePlay();
        QVERIFY(m_vm->playing());
        // Playback moves the playhead at the chosen speed.
        m_vm->faster();
        m_vm->faster();
        QCOMPARE(m_vm->speedText(), QStringLiteral("4×"));
        const qint64 before = m_vm->playheadMs();
        m_vm->advanceForTest(1000);
        QCOMPARE(m_vm->playheadMs() - before, qint64(4000));
        for (int i = 0; i < 10; ++i)
            m_vm->faster();
        QCOMPARE(m_vm->speedText(), QStringLiteral("16×"));
        QVERIFY(!m_vm->canFaster());
        for (int i = 0; i < 10; ++i)
            m_vm->slower();
        QCOMPARE(m_vm->speedText(), QStringLiteral("¼×"));
        QVERIFY(!m_vm->canSlower());
        QCOMPARE(m_vm->speeds().size(), 7);
        QVERIFY(m_vm->speeds().first().toMap().value("current").toBool());
        m_vm->setSpeed(8);
        QCOMPARE(m_vm->speedText(), QStringLiteral("8×"));
        m_vm->setSpeed(0.25);
        m_vm->seekBy(-10);
        QCOMPARE(m_vm->playheadMs(), before + 4000 - 10000);
        m_vm->goLive();
        QVERIFY(m_controller->isLive());
        QVERIFY(qAbs(m_vm->playheadX() - 0.97) < 1e-6);
    }

    void thePlayheadFollowsTheVideoOnScreen() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        m_controller->seekTo(QDateTime::fromMSecsSinceEpoch(local(13, 0)).toUTC().toString(Qt::ISODateWithMs));
        QVERIFY(m_vm->playing());
        const QObject a, b;
        // Two tiles: the playhead stays with the one further behind.
        m_controller->reportVideo(&a, local(13, 0) + 900);
        m_controller->reportVideo(&b, local(13, 0) + 400);
        m_vm->advanceForTest(1000);
        QCOMPARE(m_vm->playheadMs(), local(13, 0) + 400);
        m_controller->forgetVideo(&b);
        m_vm->advanceForTest(250);
        QCOMPARE(m_vm->playheadMs(), local(13, 0) + 900);
        // A report too old counts as no picture.
        QTest::qWait(5);
        QVERIFY(!m_controller->videoInstant(0));
        // Without video the playhead runs at the playback speed.
        m_controller->forgetVideo(&a);
        m_vm->advanceForTest(1000);
        QCOMPARE(m_vm->playheadMs(), local(13, 0) + 1900);
        // A seek drops the reports.
        m_controller->reportVideo(&a, local(13, 30));
        m_controller->seekTo(QDateTime::fromMSecsSinceEpoch(local(14, 0)).toUTC().toString(Qt::ISODateWithMs));
        QVERIFY(!m_controller->videoInstant());
        m_controller->reportVideo(&a, local(13, 30));
        m_controller->goLive();
        QVERIFY(!m_controller->videoInstant());
    }

    void seeksFromElsewhereComeIntoView() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->setWindowForTest(local(12, 0), local(15, 0));
        m_controller->seekTo(QDateTime::fromMSecsSinceEpoch(local(9, 0)).toUTC().toString(Qt::ISODateWithMs));
        QVERIFY(m_vm->playheadVisible());
        QCOMPARE(m_vm->timeText(), QStringLiteral("09:00:00"));
    }

    void jumpToTime() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_commands->trigger("time.jump");
        QVERIFY(m_vm->jumpOpen());
        // The picker opens on now, and nothing later can be picked.
        DateTimePickerModel* picker = m_vm->jumpPicker();
        QCOMPARE(picker->value(), local(18, 0));
        picker->setHour(19);
        QVERIFY(!picker->apply());
        QVERIFY(m_vm->jumpOpen());
        picker->setHour(10);
        picker->setMinute(15);
        picker->setSecond(0);
        QVERIFY(picker->apply());
        QVERIFY(!m_vm->jumpOpen());
        QCOMPARE(instantMs(), local(10, 15));
        QVERIFY(qAbs(m_vm->playheadX() - 0.5) < 1e-6);
    }

    void commandsReachTheBar() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_commands->trigger("playback.toggle");
        QVERIFY(!m_controller->isLive());
        m_commands->trigger("speed.faster");
        QCOMPARE(m_controller->speed(), 2.0);
        m_commands->trigger("speed.slower");
        m_commands->trigger("speed.slower");
        QCOMPARE(m_controller->speed(), 0.5);
        m_commands->trigger("tile.live");
        QVERIFY(m_controller->isLive());
    }

    // ------------------------------------------------------------ backend

    void showsCoverageAndEventsOfTheScenario() {
        auto* server = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        m_siteId = m_sites->addSite("Timeline");
        m_sites->addNode(m_siteId, server->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(m_siteId));
        BackendClient* client = m_sites->clientForSite(m_siteId);
        QSignalSpy perms(client, &BackendClient::permissionsChanged);
        client->signIn("admin", "e2e-password");
        if (!client->permissionsKnown())
            QVERIFY(perms.wait(5000));

        // Both cameras: three recorded spans with two five-minute gaps, and
        // eleven events, two of them ten seconds apart and merged.
        m_vm->setSelectedCameraIds({"cam-front", "cam-yard"});
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->coverage().size(), 3, 5000);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->markers().size(), 10, 5000);
        QStringList names;
        for (const QVariant& m : m_vm->markers())
            names << m.toMap().value("name").toString();
        QVERIFY(names.filter("2 events").size() == 1);
        QVERIFY(names.filter("Tamper detected at").size() == 1);
        const QVariantMap last = m_vm->coverage().last().toMap();
        QVERIFY(qAbs(last["x"].toDouble() + last["w"].toDouble() - 0.97) < 0.01);

        // Event navigation walks the loaded events from the playhead.
        QVERIFY(m_vm->hasPreviousEvent());
        QVERIFY(!m_vm->hasNextEvent());
        m_vm->previousEvent();
        QVERIFY(!m_controller->isLive());
        const qint64 lineCrossing = instantMs();
        QVERIFY(qAbs(QDateTime::currentMSecsSinceEpoch() - 600 * 1000 - lineCrossing) < 5000);
        m_vm->previousEvent();
        QVERIFY(instantMs() < lineCrossing);
        m_vm->nextEvent();
        QCOMPARE(instantMs(), lineCrossing);

        // One camera: only its own two chunks, merged into one span.
        m_vm->goLive();
        m_vm->setSelectedCameraIds({"cam-front"});
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->markers().size(), 2, 5000);
        QCOMPARE(m_vm->coverage().size(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->scopeText(), QStringLiteral("Front Door"), 5000);

        // Coverage and events come from one call each for the driven
        // cameras, never one per camera.
        auto requests = [&]() {
            QStringList paths;
            bool done = false;
            client->get("/__fake/requests", this, [&](QRestReply& reply) {
                for (const QJsonValue& v : reply.readJson()->array())
                    paths << v["path"].toString();
                done = true;
            });
            [&]() { QTRY_VERIFY_WITH_TIMEOUT(done, 5000); }();
            return paths;
        };
        QStringList paths = requests();
        QVERIFY(paths.filter(QRegularExpression("^/cameras/[^/]+/(events|recordings)")).isEmpty());
        QVERIFY(!paths.filter("/events?camera_id=cam-front&from=").isEmpty());
        QVERIFY(!paths.filter("/recordings/coverage?camera_id=cam-front&from=").isEmpty());
        QVERIFY(paths.filter("/recordings/daily-summary").isEmpty());

        // Past 7 days the scale shows each day's sessions: today's three
        // spans and the sessions 9 and 12 days ago.
        m_vm->setSelectedCameraIds({"cam-front", "cam-yard"});
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        m_vm->setWindowForTest(nowMs - 14 * 24 * 3600 * 1000LL, nowMs);
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->coverage().size(), 5, 5000);
        paths = requests();
        QVERIFY(!paths.filter("/recordings/daily-summary?camera_ids=cam-front,cam-yard&from=").isEmpty());

        // The jump-to-time picker marks the days the driven cameras recorded.
        m_vm->requestJump();
        QTRY_VERIFY_WITH_TIMEOUT(!m_vm->jumpPicker()->recordedDays().isEmpty(), 5000);
        m_vm->setJumpOpen(false);
    }

    void thePickerReadsTimesInTheSitesZone() {
        m_vm->setNowForTest(QDateTime::fromMSecsSinceEpoch(local(18, 0)));
        m_vm->requestJump();
        QCOMPARE(m_vm->jumpPicker()->timeZone(), QString());
        QCOMPARE(m_vm->jumpPicker()->zoneName(), QString::fromUtf8(QTimeZone::systemTimeZoneId()));
        m_vm->setJumpOpen(false);
    }

    // An enlarged tile of another site's camera ("site/camera") scopes the
    // bar to it: coverage and events come from that site, by its own id.
    void anotherSitesCameraShowsItsSitesRecordings() {
        auto* home = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        auto* depot = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        const QString a = m_sites->addSite("Home");
        m_sites->addNode(a, home->url());
        const QString b = m_sites->addSite("Depot");
        m_sites->addNode(b, depot->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        BackendClient* depotClient = m_sites->clientForSite(b);
        depotClient->signIn("admin", "e2e-password");
        m_sites->clientForSite(a)->signIn("admin", "e2e-password");
        QTRY_VERIFY_WITH_TIMEOUT(depotClient->hasSession(), 5000);

        m_controller->seekTo(QDateTime::currentDateTimeUtc().addSecs(-900).toString(Qt::ISODate),
                             b + "/cam-front");
        QCOMPARE(m_vm->drivenCameraIds(), QStringList{b + "/cam-front"});
        QTRY_COMPARE_WITH_TIMEOUT(m_vm->coverage().size(), 1, 5000);
        auto coverageAsked = [&](FakeBackendServer* server) {
            QStringList paths;
            bool done = false;
            BackendClient probe(QStringLiteral("probe"), QUrl(server->url()));
            probe.get("/__fake/requests", this, [&](QRestReply& reply) {
                for (const QJsonValue& v : reply.readJson()->array())
                    paths << v["path"].toString();
                done = true;
            });
            [&]() { QTRY_VERIFY_WITH_TIMEOUT(done, 5000); }();
            return !paths.filter("/recordings/coverage?camera_id=cam-front&from=").isEmpty();
        };
        QVERIFY(coverageAsked(depot));
        QVERIFY(!coverageAsked(home));
        m_sites->removeSite(b);
        m_sites->removeSite(a);
    }

    // "All cameras" with a layout that mixes sites: one bulk coverage call
    // and one events call per site, merged into one band.
    void allCamerasMergesEverySiteOfTheLayout() {
        auto* home = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        auto* depot = new FakeBackendServer(QFINDTESTDATA("../e2e/scenario.json"), 0, this);
        const QString a = m_sites->addSite("Home");
        m_sites->addNode(a, home->url());
        const QString b = m_sites->addSite("Depot");
        m_sites->addNode(b, depot->url());
        m_sites->setActiveSiteIndex(m_sites->siteIndexById(a));
        for (const QString& site : {a, b}) {
            BackendClient* client = m_sites->clientForSite(site);
            client->signIn("admin", "e2e-password");
            QTRY_VERIFY_WITH_TIMEOUT(client->hasSession(), 5000);
        }
        QTRY_COMPARE_WITH_TIMEOUT(m_cameras->rowCount(), 2, 5000);
        const auto eventCount = [this]() {
            int n = 0;
            for (const QVariant& m : m_vm->markers())
                n += m.toMap().value("count").toInt();
            return n;
        };
        // The active site alone first.
        QTRY_VERIFY_WITH_TIMEOUT(eventCount() > 0, 5000);
        QTest::qWait(300);
        const int homeOnly = eventCount();

        TileLayoutModel layout(m_db);
        layout.setActiveSiteId(a);
        layout.setActiveProfileId(layout.createProfile("Merged " + a));
        layout.assignCamera(layout.addTile(), "cam-front");
        layout.assignCamera(layout.addTile(), "cam-front", b);
        m_vm->setLayout(&layout);
        QVERIFY(m_vm->drivenCameraIds().contains(b + "/cam-front"));
        QTRY_VERIFY_WITH_TIMEOUT(eventCount() > homeOnly, 5000);

        auto asked = [&](FakeBackendServer* server, const QString& prefix) {
            QStringList paths;
            bool done = false;
            BackendClient probe(QStringLiteral("probe"), QUrl(server->url()));
            probe.get("/__fake/requests", this, [&](QRestReply& reply) {
                for (const QJsonValue& v : reply.readJson()->array())
                    paths << v["path"].toString();
                done = true;
            });
            [&]() { QTRY_VERIFY_WITH_TIMEOUT(done, 5000); }();
            return paths.filter(prefix).size();
        };
        // The other site is asked only for its cameras in the layout.
        QVERIFY(asked(depot, "/recordings/coverage?camera_id=cam-front&from=") >= 1);
        QVERIFY(asked(depot, "/events?camera_id=cam-front&from=") >= 1);
        QVERIFY(asked(home, "/recordings/coverage?from=") >= 1);
        m_vm->setLayout(nullptr);
        m_sites->removeSite(b);
        m_sites->removeSite(a);
    }
};

QTEST_MAIN(TestTimelineViewModel)
#include "tst_TimelineViewModel.moc"
