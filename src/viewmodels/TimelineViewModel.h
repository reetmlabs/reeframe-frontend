// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "DateTimePickerModel.h"
#include "QmlInstance.h"

#include <QColor>
#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <utility>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class SiteFacts;
class CommandRegistry;
class SiteManager;
class TileLayoutModel;
class TimelineController;

// The timeline bar under the Live matrix: the visible time window with its
// zoom and pan, the scale's ticks, the recording coverage and the event
// markers of the cameras it drives, the playhead, speed and the transport.
// Positions are fractions of the scale's width (0 at the left edge, 1 at the
// right), so QML only multiplies by its width.
class TimelineViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Timeline)
    QML_SINGLETON

    Q_PROPERTY(bool live READ live NOTIFY stateChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(QString speedText READ speedText NOTIFY stateChanged)
    Q_PROPERTY(bool canSlower READ canSlower NOTIFY stateChanged)
    Q_PROPERTY(bool canFaster READ canFaster NOTIFY stateChanged)
    // Frame steps work in playback only.
    Q_PROPERTY(bool canStepFrame READ canStepFrame NOTIFY stateChanged)
    Q_PROPERTY(bool hasPreviousEvent READ hasPreviousEvent NOTIFY eventNavChanged)
    Q_PROPERTY(bool hasNextEvent READ hasNextEvent NOTIFY eventNavChanged)

    // "13:24:10", and "Playback · 1 camera" or "Live · All cameras" under it.
    Q_PROPERTY(QString timeText READ timeText NOTIFY playheadChanged)
    Q_PROPERTY(QString subText READ subText NOTIFY stateChanged)
    // What the bar drives: "All cameras", "Lobby" or "Lobby, Gate 2".
    Q_PROPERTY(QString scopeText READ scopeText NOTIFY stateChanged)
    // For screen readers: the scale's range and the playhead.
    Q_PROPERTY(QString rangeText READ rangeText NOTIFY scaleChanged)
    Q_PROPERTY(QString playheadText READ playheadText NOTIFY playheadChanged)

    Q_PROPERTY(double playheadX READ playheadX NOTIFY playheadChanged)
    Q_PROPERTY(bool playheadVisible READ playheadVisible NOTIFY playheadChanged)
    // [{x, label, major}] in time order.
    Q_PROPERTY(QVariantList ticks READ ticks NOTIFY scaleChanged)
    // [{x, w}]: where at least one of the cameras recorded.
    Q_PROPERTY(QVariantList coverage READ coverage NOTIFY scaleChanged)
    // [{x, color, count, name}]: events closer than a few pixels merge into one.
    Q_PROPERTY(QVariantList markers READ markers NOTIFY scaleChanged)

    // The scale's width in pixels, for tick spacing and marker merging.
    Q_PROPERTY(double scaleWidth READ scaleWidth WRITE setScaleWidth NOTIFY scaleChanged)
    // The cameras selected in Live; none means all cameras.
    Q_PROPERTY(QStringList selectedCameraIds READ selectedCameraIds WRITE setSelectedCameraIds
                   NOTIFY stateChanged)
    // The jump-to-time picker is open (T).
    Q_PROPERTY(bool jumpOpen READ jumpOpen WRITE setJumpOpen NOTIFY jumpOpenChanged)
    // What the jump-to-time picker shows: the site's zone, the days the
    // driven cameras recorded, and nothing later than now.
    Q_PROPERTY(DateTimePickerModel* jumpPicker READ jumpPicker CONSTANT)
    // [{label, value, current}] for the speed menu.
    Q_PROPERTY(QVariantList speeds READ speeds NOTIFY stateChanged)

  public:
    static TimelineViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<TimelineViewModel>::get();
    }
    TimelineViewModel(TimelineController* controller, SiteManager* sites, CameraModel* cameras,
                      CommandRegistry* commands, QObject* parent = nullptr);

    struct Span {
        qint64 start = 0;
        qint64 end = 0;
        bool operator==(const Span& o) const { return start == o.start && end == o.end; }
    };
    struct Event {
        qint64 at = 0;
        QString type;
        QString cameraId;
    };
    struct Marker {
        qint64 at = 0;  // The first event's time.
        double x = 0;
        int count = 0;
        QString tone;  // danger, warning, accent or ok.
        QString name;
    };
    struct Tick {
        qint64 at = 0;
        bool major = false;
        QString label;
    };

    // Pure helpers, public for the unit tests.
    static QList<Span> mergeSpans(QList<Span> spans);
    static QList<Tick> ticksFor(qint64 start, qint64 end, double widthPx);
    static QList<Marker> mergeMarkers(QList<Event> events, qint64 start, qint64 end,
                                      double widthPx, double minGapPx = 6);
    static QString toneFor(const QString& eventType);
    static QString labelFor(const QString& eventType);
    static QString speedLabel(double speed);
    // The dates of days with recordings in a /recordings/daily-summary reply.
    static QStringList recordedDaysIn(const QJsonArray& rows);

    static constexpr qint64 kMinSpanMs = 60 * 1000;
    static constexpr qint64 kMaxSpanMs = 30LL * 24 * 3600 * 1000;
    static constexpr qint64 kDefaultSpanMs = 3 * 3600 * 1000;
    static constexpr qint64 kFrameMs = 40;

    bool live() const;
    bool playing() const;
    QString speedText() const;
    bool canSlower() const;
    bool canFaster() const;
    bool canStepFrame() const { return !live(); }
    bool hasPreviousEvent() const;
    bool hasNextEvent() const;
    QString timeText() const;
    QString subText() const;
    QString scopeText() const;
    QString rangeText() const;
    QString playheadText() const;
    double playheadX() const { return fractionFor(m_playhead); }
    bool playheadVisible() const;
    QVariantList ticks() const { return m_ticks; }
    QVariantList coverage() const { return m_coverage; }
    QVariantList markers() const { return m_markerList; }
    double scaleWidth() const { return m_width; }
    void setScaleWidth(double px);
    QStringList selectedCameraIds() const { return m_selected; }
    void setSelectedCameraIds(const QStringList& ids);
    bool jumpOpen() const { return m_jumpOpen; }
    void setJumpOpen(bool open);
    DateTimePickerModel* jumpPicker() const { return m_jumpPicker; }
    QVariantList speeds() const;

    qint64 viewStart() const { return m_start; }
    qint64 viewEnd() const { return m_end; }
    qint64 playheadMs() const { return m_playhead; }
    // The cameras whose recordings and events the bar shows, as camera keys:
    // another site's camera is "site/camera" and its recordings come from
    // that site. With nothing selected or scoped: every camera of the active
    // site and the cameras of the layout's other sites.
    QStringList drivenCameraIds() const;

    Q_INVOKABLE void goLive();
    Q_INVOKABLE void togglePlay();
    Q_INVOKABLE void stepFrame(int direction);
    Q_INVOKABLE void seekBy(int seconds);
    Q_INVOKABLE void previousEvent();
    Q_INVOKABLE void nextEvent();
    Q_INVOKABLE void slower();
    Q_INVOKABLE void faster();
    Q_INVOKABLE void setSpeed(double speed);
    Q_INVOKABLE void seekToX(double fraction);
    Q_INVOKABLE void seekToMarker(int index);
    // Wheel zoom around a point of the scale; steps > 0 zooms in.
    Q_INVOKABLE void zoomAt(double fraction, double steps);
    // Press, move and release on the scale: a drag pans, a click seeks.
    Q_INVOKABLE void pressAt(double px);
    Q_INVOKABLE void moveTo(double px);
    Q_INVOKABLE void releaseAt(double px);
    // Opens the jump-to-time picker (T) on the playhead; jumpTo() closes it.
    Q_INVOKABLE void requestJump();
    Q_INVOKABLE void jumpTo(qint64 ms);

    // The layout on the grid: "All cameras" also covers its other sites.
    void setLayout(TileLayoutModel* layout);
    // The site's time zone for the jump-to-time picker.
    void setSiteFacts(SiteFacts* facts);

    // Test seams. The clock stops at the given time; screenshots need it.
    Q_INVOKABLE void setClockForTest(const QString& isoTime) {
        setNowForTest(QDateTime::fromString(isoTime, Qt::ISODate));
    }
    void setNowForTest(const QDateTime& now);
    void setWindowForTest(qint64 start, qint64 end);
    void advanceForTest(int ms) { tick(ms); }

  signals:
    void stateChanged();
    void playheadChanged();
    void scaleChanged();
    void eventNavChanged();
    void jumpOpenChanged();

  private:
    qint64 now() const;
    double fractionFor(qint64 ms) const;
    qint64 msAt(double fraction) const;
    void setWindow(qint64 start, qint64 end);
    void followLive();
    void seekToMs(qint64 ms, bool keepState);
    QString scopeForSeek() const;
    void onSeek();
    void onControllerChanged();
    void onCommand(const QString& id);
    void tick(int elapsedMs);
    void rebuildScale();
    void rebuildMarkers();
    void scheduleFetch();
    void fetch();
    // site's cameras are its own ids; the data is kept under camera keys.
    void applyCoverage(const QString& site, const QStringList& cameras, const QJsonObject& root);
    void fetchDailyCoverage(BackendClient* client, const QString& site, const QStringList& cameras,
                            int generation);
    static bool usesDailyCoverage(qint64 span);
    void fetchEvents(BackendClient* client, const QString& site, const QStringList& cameras,
                     const QString& query, int generation, const QString& cursor, int pagesLeft);
    QString keyFor(const QString& site, const QString& cameraId) const;
    // Swaps in one site's recordings, keeping the other sites'.
    void replaceRecordings(const QString& site, QHash<QString, QList<Span>> recordings);
    void refetchIfNeeded();
    const Event* neighbourEvent(int direction) const;
    // The driven cameras grouped by site, sites in first-seen order.
    QList<std::pair<QString, QStringList>> camerasBySite(const QStringList& keys) const;
    void syncJumpZone();
    // Asks which days of the picker's grid hold recordings.
    void fetchRecordedDays();

    QPointer<TimelineController> m_controller;
    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    QPointer<TileLayoutModel> m_layout;
    QPointer<SiteFacts> m_siteFacts;
    DateTimePickerModel* m_jumpPicker = nullptr;
    QString m_daysAsked;
    int m_daysGeneration = 0;

    qint64 m_start = 0;
    qint64 m_end = 0;
    qint64 m_playhead = 0;
    bool m_following = true;
    double m_width = 800;
    QStringList m_selected;

    // Drag state, in pixels and the window at the press.
    bool m_pressed = false;
    bool m_dragging = false;
    double m_pressPx = 0;
    qint64 m_pressStart = 0;

    QVariantList m_ticks;
    QVariantList m_coverage;
    QVariantList m_markerList;
    QList<Marker> m_markers;

    // Loaded data per camera, for the range m_fetchFrom..m_fetchTo.
    QHash<QString, QList<Span>> m_recordings;
    QHash<QString, QList<Event>> m_events;
    // Events still paging in, per site.
    QHash<QString, QHash<QString, QList<Event>>> m_pendingEvents;
    qint64 m_fetchFrom = 0;
    qint64 m_fetchTo = 0;
    // The driven camera keys at the last fetch.
    QStringList m_fetchedKeys;
    bool m_fetchedDaily = false;
    // The active site at the last fetch: bare ids are its cameras.
    QString m_fetchedSite;
    int m_generation = 0;
    QTimer m_fetchDelay;
    QTimer m_refresh;

    QTimer m_ticker;
    QDateTime m_nowOverride;
    bool m_jumpOpen = false;
};
