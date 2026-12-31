// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LivePackets.h"
#include "LiveTransport.h"
#include "LiveCtl.h"
#include "LiveSession.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using LiveTransport::Mode;
using Use = LiveTransport::Policy::Use;

// When WebRTC gives way to the restream, and what a WebRTC session hands
// the decoder.
class tst_LiveTransport : public QObject {
    Q_OBJECT

    static QByteArray annexB(std::initializer_list<int> headers) {
        QByteArray out;
        for (int h : headers)
            out += QByteArray("\x00\x00\x00\x01", 4) + char(h) + QByteArray("\x11\x22", 2);
        return out;
    }

  private slots:
    void modesAreStoredAsWords() {
        QCOMPARE(LiveTransport::modeName(Mode::WebRtc), QStringLiteral("webrtc"));
        QCOMPARE(LiveTransport::modeName(Mode::WebRtcOnly), QStringLiteral("webrtc-only"));
        QCOMPARE(LiveTransport::modeName(Mode::Rtsp), QStringLiteral("rtsp"));
        QCOMPARE(LiveTransport::modeFromString("webrtc-only"), Mode::WebRtcOnly);
        QCOMPARE(LiveTransport::modeFromString("rtsp"), Mode::Rtsp);
        // Nothing stored yet, or something unknown: the default.
        QCOMPARE(LiveTransport::modeFromString(""), Mode::WebRtc);
        QCOMPARE(LiveTransport::modeFromString("carrier pigeon"), Mode::WebRtc);
    }

    void webRtcFallsBackToTheRestreamForTheRestOfTheView() {
        LiveTransport::Policy p;
        QCOMPARE(p.start(Mode::WebRtc, true), Use::WebRtc);
        QVERIFY(!p.fellBack());
        QCOMPARE(p.webRtcFailed(), Use::Rtsp);
        QVERIFY(p.fellBack());
        // Restream failures later don't bring WebRTC back in this view.
        QCOMPARE(p.webRtcFailed(), Use::Rtsp);
        // The next view tries WebRTC again.
        QCOMPARE(p.start(Mode::WebRtc, true), Use::WebRtc);
        QVERIFY(!p.fellBack());
    }

    void webRtcOnlyNeverFallsBack() {
        LiveTransport::Policy p;
        QCOMPARE(p.start(Mode::WebRtcOnly, true), Use::WebRtc);
        QCOMPARE(p.webRtcFailed(), Use::WebRtc);
        QVERIFY(!p.fellBack());
    }

    void rtspNeverTriesWebRtc() {
        LiveTransport::Policy p;
        QCOMPARE(p.start(Mode::Rtsp, true), Use::Rtsp);
        QCOMPARE(p.webRtcFailed(), Use::Rtsp);
        QVERIFY(!p.fellBack());
    }

    void aStreamWithoutASiteUsesTheRestream() {
        LiveTransport::Policy p;
        QCOMPARE(p.start(Mode::WebRtc, false), Use::Rtsp);
        QVERIFY(!p.fellBack());
    }

    void keyframesAreFoundByTheirNalUnits() {
        using C = LivePackets::Codec;
        // H.264: SPS 0x67, PPS 0x68, IDR 0x65; a P slice is 0x41.
        QVERIFY(LivePackets::isKeyframe(C::H264, annexB({0x67, 0x68, 0x65})));
        QVERIFY(!LivePackets::isKeyframe(C::H264, annexB({0x41})));
        // H.265 headers: type in bits 1-6. VPS 32, IDR_W_RADL 19, CRA 21, TRAIL_R 1.
        QVERIFY(LivePackets::isKeyframe(C::H265, annexB({32 << 1, 19 << 1})));
        QVERIFY(LivePackets::isKeyframe(C::H265, annexB({21 << 1})));
        QVERIFY(!LivePackets::isKeyframe(C::H265, annexB({1 << 1})));
        // Short start codes too.
        QVERIFY(LivePackets::isKeyframe(C::H264, QByteArray("\x00\x00\x01\x65\x01", 5)));
        QVERIFY(!LivePackets::isKeyframe(C::H264, QByteArray()));
    }

    void decodingStartsAtAKeyframe() {
        LivePackets q;
        q.push(annexB({0x41}), LivePackets::Codec::H264);
        LivePackets::Packet p;
        QVERIFY(!q.pop(&p, 0));
        q.push(annexB({0x65}), LivePackets::Codec::H264);
        q.push(annexB({0x41}), LivePackets::Codec::H264);
        QVERIFY(q.pop(&p, 0));
        QVERIFY(p.keyframe);
        QCOMPARE(p.codec, LivePackets::Codec::H264);
        QVERIFY(q.pop(&p, 0));
        QVERIFY(!p.keyframe);
    }

    void aDecoderFallingBehindStartsAgainAtTheNextKeyframe() {
        LivePackets q;
        q.push(annexB({0x65}), LivePackets::Codec::H264);
        for (std::size_t i = 1; i < LivePackets::kMaxQueued + 5; ++i)
            q.push(annexB({0x41}), LivePackets::Codec::H264);
        LivePackets::Packet p;
        QVERIFY(!q.pop(&p, 0));
        q.push(annexB({0x65}), LivePackets::Codec::H264);
        QVERIFY(q.pop(&p, 0));
        QVERIFY(p.keyframe);
    }

    void closingEndsTheWait() {
        LivePackets q;
        q.close(QStringLiteral("gone"));
        LivePackets::Packet p;
        QVERIFY(!q.pop(&p, 1000));
        QString reason;
        QVERIFY(q.isClosed(&reason));
        QCOMPARE(reason, QStringLiteral("gone"));
        // Nothing gets in after.
        q.push(annexB({0x65}), LivePackets::Codec::H264);
        QVERIFY(!q.pop(&p, 0));
    }

    void theCameraAndQualityComeFromTheRestream() {
        using S = LiveSession::Stream;
        // The backend names restreams after the camera's id without hyphens.
        QCOMPARE(LiveSession::streamFor("rtsps://10.0.0.5:8554/9a59298f13f144c6beb36648b81baf18/sub"),
                 (S{"9a59298f-13f1-44c6-beb3-6648b81baf18", "sub"}));
        QCOMPARE(LiveSession::streamFor("rtsp://h:8554/9a59298f13f144c6beb36648b81baf18"),
                 (S{"9a59298f-13f1-44c6-beb3-6648b81baf18", "main"}));
        // Other ids stay as they are.
        QCOMPARE(LiveSession::streamFor("rtsp://127.0.0.1:1/cam-front/sub"), (S{"cam-front", "sub"}));
    }

    void ctlRequestsCarryIdTypeAndVersion() {
        const auto object = [](const QByteArray& json) { return QJsonDocument::fromJson(json).object(); };
        QCOMPARE(object(LiveCtl::liveStart(1, "cam-1", "0", "main")),
                 QJsonObject({{"id", 1}, {"type", "live.start"}, {"v", 1},
                              {"camera", "cam-1"}, {"mid", "0"}, {"quality", "main"}}));
        QCOMPARE(object(LiveCtl::qualitySet(2, "0", "sub")),
                 QJsonObject({{"id", 2}, {"type", "quality.set"}, {"v", 1}, {"mid", "0"}, {"quality", "sub"}}));
        QCOMPARE(object(LiveCtl::ping(3)), QJsonObject({{"id", 3}, {"type", "ping"}, {"v", 1}}));
    }

    void ctlRepliesAreRead() {
        const LiveCtl::Reply state = LiveCtl::read(
            R"({"id":1,"type":"quality.state","v":1,"mid":"0","requested":"sub","actual":"sub","reason":"requested"})");
        QCOMPARE(state.type, QStringLiteral("quality.state"));
        QCOMPARE(state.id.toInt(), 1);
        QCOMPARE(state.actual, QStringLiteral("sub"));
        QCOMPARE(state.reason, QStringLiteral("requested"));
        const LiveCtl::Reply error = LiveCtl::read(
            R"({"id":4,"type":"error","v":1,"code":"unknown_camera","message":"no camera x"})");
        QCOMPARE(error.code, QStringLiteral("unknown_camera"));
        QCOMPARE(error.message, QStringLiteral("no camera x"));
        // A notice the server sent on its own has no id.
        QVERIFY(LiveCtl::read(R"({"id":null,"type":"quality.state","v":1,"mid":"0","actual":"main"})").id.isNull());
        // Another version, or no JSON, reads as nothing.
        QVERIFY(LiveCtl::read(R"({"id":1,"type":"pong","v":2})").type.isEmpty());
        QVERIFY(LiveCtl::read("not json").type.isEmpty());
    }

    void theAnswerSaysWhichPayloadTypeIsWhichCodec() {
        using C = LivePackets::Codec;
        const QString both = "v=0\r\nm=audio 9 UDP/TLS/RTP/SAVPF 111\r\na=rtpmap:111 opus/48000/2\r\n"
                             "m=video 9 UDP/TLS/RTP/SAVPF 96 97 98\r\na=rtpmap:96 H264/90000\r\n"
                             "a=fmtp:96 packetization-mode=1\r\na=rtpmap:97 H265/90000\r\n"
                             "a=rtpmap:98 VP8/90000\r\n";
        const QMap<int, C> codecs = LiveSession::answerCodecs(both);
        QCOMPARE(codecs.size(), 2);
        QCOMPARE(codecs.value(96), C::H264);
        QCOMPARE(codecs.value(97), C::H265);
        QCOMPARE(LiveSession::answerCodecs("v=0\nm=video 9 RTP 102\na=rtpmap:102 h264/90000\n").value(102),
                 C::H264);
        QVERIFY(LiveSession::answerCodecs("v=0\r\nm=video 9 RTP 98\r\na=rtpmap:98 VP8/90000\r\n").isEmpty());
        QVERIFY(LiveSession::answerCodecs("v=0\r\nm=audio 9 RTP 96\r\na=rtpmap:96 H264/90000\r\n").isEmpty());
    }
};

QTEST_GUILESS_MAIN(tst_LiveTransport)
#include "tst_LiveTransport.moc"
