// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

// What a camera tile shows: its video, or a state in its middle (icon and
// title), and whether the last frame stays visible dimmed with a
// "Reconnecting" mark. CameraTile sets the inputs and only lays out the
// outputs.
class CameraTileState : public QObject {
    Q_OBJECT
    QML_ELEMENT

    // Inputs
    Q_PROPERTY(QString cameraKey READ cameraKey WRITE setCameraKey NOTIFY inputsChanged)
    // Showing live video rather than recordings.
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY inputsChanged)
    // The live stream is showing frames.
    Q_PROPERTY(bool streaming READ streaming WRITE setStreaming NOTIFY inputsChanged)
    // The tile has a restream, or one is being requested.
    Q_PROPERTY(bool wantsStream READ wantsStream WRITE setWantsStream NOTIFY inputsChanged)
    Q_PROPERTY(bool siteSignedOut READ siteSignedOut WRITE setSiteSignedOut NOTIFY inputsChanged)
    Q_PROPERTY(QString siteName READ siteName WRITE setSiteName NOTIFY inputsChanged)
    // idle | resolving | ready | gap | error, for recordings.
    Q_PROPERTY(QString playbackState READ playbackState WRITE setPlaybackState NOTIFY inputsChanged)
    Q_PROPERTY(qreal width READ width WRITE setWidth NOTIFY inputsChanged)
    // The timeline's moment (ISO 8601) while showing recordings.
    Q_PROPERTY(QString instant READ instant WRITE setInstant NOTIFY inputsChanged)

    // Outputs
    Q_PROPERTY(Kind kind READ kind NOTIFY stateChanged)
    // A state is shown in the middle of the tile instead of video.
    Q_PROPERTY(bool showsState READ showsState NOTIFY stateChanged)
    // The stream was lost: its last frame stays, dimmed, under a mark.
    Q_PROPERTY(bool reconnecting READ reconnecting NOTIFY stateChanged)
    Q_PROPERTY(QString icon READ icon NOTIFY stateChanged)
    Q_PROPERTY(QString title READ title NOTIFY stateChanged)
    // The state has a Sign in action.
    Q_PROPERTY(bool offersSignIn READ offersSignIn NOTIFY stateChanged)
    // Narrow tiles show their state as an icon only.
    Q_PROPERTY(bool compact READ compact NOTIFY stateChanged)
    // The playback badge's time ("13:24:10"), empty while live.
    Q_PROPERTY(QString playbackTime READ playbackTime NOTIFY playbackTimeChanged)

  public:
    enum Kind { Video, Connecting, Reconnecting, NoLiveView, SignIn, Loading, NoFootage, PlaybackError };
    Q_ENUM(Kind)

    // Narrower than this, a tile is compact.
    static constexpr qreal kCompactWidth = 160;

    explicit CameraTileState(QObject* parent = nullptr);

    QString cameraKey() const { return m_cameraKey; }
    void setCameraKey(const QString& key);
    bool live() const { return m_live; }
    void setLive(bool live);
    bool streaming() const { return m_streaming; }
    void setStreaming(bool streaming);
    bool wantsStream() const { return m_wantsStream; }
    void setWantsStream(bool wants);
    bool siteSignedOut() const { return m_siteSignedOut; }
    void setSiteSignedOut(bool signedOut);
    QString siteName() const { return m_siteName; }
    void setSiteName(const QString& name);
    QString playbackState() const { return m_playbackState; }
    void setPlaybackState(const QString& state);
    qreal width() const { return m_width; }
    void setWidth(qreal width);
    QString instant() const { return m_instant; }
    void setInstant(const QString& instant);

    Kind kind() const { return m_kind; }
    bool showsState() const { return m_kind != Video && m_kind != Reconnecting; }
    bool reconnecting() const { return m_kind == Reconnecting; }
    QString icon() const;
    QString title() const;
    bool offersSignIn() const { return m_kind == SignIn; }
    bool compact() const { return m_width > 0 && m_width < kCompactWidth; }
    QString playbackTime() const;

  signals:
    void inputsChanged();
    void stateChanged();
    void playbackTimeChanged();

  private:
    void update();
    template <typename T> void set(T& field, const T& value);

    QString m_cameraKey;
    bool m_live = true;
    bool m_streaming = false;
    bool m_wantsStream = false;
    bool m_siteSignedOut = false;
    QString m_siteName;
    QString m_playbackState = QStringLiteral("idle");
    qreal m_width = 0;
    QString m_instant;
    // The current camera has shown live video since it was put on the tile.
    bool m_hadVideo = false;
    Kind m_kind = NoLiveView;
    bool m_compact = false;
};
