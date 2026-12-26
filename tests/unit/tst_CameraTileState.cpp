// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "CameraTileState.h"

#include <QDateTime>
#include <QSignalSpy>
#include <QTest>

class TestCameraTileState : public QObject {
    Q_OBJECT

  private slots:
    void aNewStreamConnectsThenShowsVideo() {
        CameraTileState s;
        s.setCameraKey(QStringLiteral("cam-1"));
        QCOMPARE(s.kind(), CameraTileState::NoLiveView);
        s.setWantsStream(true);
        QCOMPARE(s.kind(), CameraTileState::Connecting);
        QVERIFY(s.showsState());
        QCOMPARE(s.icon(), QStringLiteral("loader-2"));
        s.setStreaming(true);
        QCOMPARE(s.kind(), CameraTileState::Video);
        QVERIFY(!s.showsState());
    }

    void aLostStreamKeepsItsLastFrameUnderAMark() {
        CameraTileState s;
        s.setCameraKey(QStringLiteral("cam-1"));
        s.setWantsStream(true);
        s.setStreaming(true);
        s.setStreaming(false);
        QCOMPARE(s.kind(), CameraTileState::Reconnecting);
        QVERIFY(s.reconnecting());
        QVERIFY(!s.showsState());
        QCOMPARE(s.title(), QStringLiteral("Reconnecting"));
    }

    void anotherCameraStartsOverAsConnecting() {
        CameraTileState s;
        s.setCameraKey(QStringLiteral("cam-1"));
        s.setWantsStream(true);
        s.setStreaming(true);
        s.setStreaming(false);
        s.setCameraKey(QStringLiteral("cam-2"));
        QCOMPARE(s.kind(), CameraTileState::Connecting);
    }

    void aSignedOutSiteAsksForSignIn() {
        CameraTileState s;
        s.setWantsStream(true);
        s.setSiteName(QStringLiteral("Depot East"));
        s.setSiteSignedOut(true);
        QCOMPARE(s.kind(), CameraTileState::SignIn);
        QVERIFY(s.offersSignIn());
        QCOMPARE(s.title(), QStringLiteral("Sign in to Depot East"));
    }

    void playbackShowsItsOwnStates() {
        CameraTileState s;
        s.setWantsStream(true);
        s.setStreaming(true);
        s.setLive(false);
        QCOMPARE(s.kind(), CameraTileState::Loading);
        s.setPlaybackState(QStringLiteral("gap"));
        QCOMPARE(s.kind(), CameraTileState::NoFootage);
        s.setPlaybackState(QStringLiteral("error"));
        QCOMPARE(s.kind(), CameraTileState::PlaybackError);
        s.setPlaybackState(QStringLiteral("ready"));
        QCOMPARE(s.kind(), CameraTileState::Video);
        // Back to live, where the stream kept running.
        s.setLive(true);
        QCOMPARE(s.kind(), CameraTileState::Video);
    }

    void thePlaybackBadgeShowsTheTimelinesMoment() {
        CameraTileState s;
        const QDateTime at(QDate(2026, 12, 26), QTime(13, 24, 10));
        s.setInstant(at.toUTC().toString(Qt::ISODateWithMs));
        QCOMPARE(s.playbackTime(), QString());
        s.setLive(false);
        QCOMPARE(s.playbackTime(), QStringLiteral("13:24:10"));
    }

    void narrowTilesAreCompact() {
        CameraTileState s;
        QSignalSpy changed(&s, &CameraTileState::stateChanged);
        s.setWidth(200);
        QVERIFY(!s.compact());
        s.setWidth(CameraTileState::kCompactWidth - 1);
        QVERIFY(s.compact());
        QCOMPARE(changed.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestCameraTileState)
#include "tst_CameraTileState.moc"
