// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class CameraModel;

// The Cameras inspector's form for one camera: an edit copy of its
// settings, whether it changed and is valid, and Save, which sends only
// what changed (fields, recording on or off, retention).
class CameraFormViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CameraForm)
    Q_PROPERTY(QString cameraId READ cameraId WRITE setCameraId NOTIFY cameraIdChanged)
    Q_PROPERTY(bool hasCamera READ hasCamera NOTIFY cameraIdChanged)
    Q_PROPERTY(QString title READ title NOTIFY formChanged)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY formChanged)

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY formChanged)
    Q_PROPERTY(QString location READ location WRITE setLocation NOTIFY formChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY formChanged)
    Q_PROPERTY(QString rtspUrl READ rtspUrl WRITE setRtspUrl NOTIFY formChanged)
    Q_PROPERTY(QString subRtspUrl READ subRtspUrl WRITE setSubRtspUrl NOTIFY formChanged)
    Q_PROPERTY(QString username READ username WRITE setUsername NOTIFY formChanged)
    // Empty keeps the stored password.
    Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY formChanged)
    // 0 sub, 1 main.
    Q_PROPERTY(int liveStreamIndex READ liveStreamIndex WRITE setLiveStreamIndex NOTIFY formChanged)
    Q_PROPERTY(bool motionEnabled READ motionEnabled WRITE setMotionEnabled NOTIFY formChanged)
    // 0 key frames, 1 every frame.
    Q_PROPERTY(int motionModeIndex READ motionModeIndex WRITE setMotionModeIndex NOTIFY formChanged)
    // 0 records, 1 doesn't.
    Q_PROPERTY(int recordingIndex READ recordingIndex WRITE setRecordingIndex NOTIFY formChanged)
    // 0 the server's default, 1 its own number of days.
    Q_PROPERTY(int retentionIndex READ retentionIndex WRITE setRetentionIndex NOTIFY formChanged)
    Q_PROPERTY(int retentionDays READ retentionDays WRITE setRetentionDays NOTIFY formChanged)

    Q_PROPERTY(QString nameError READ nameError NOTIFY formChanged)
    Q_PROPERTY(QString rtspError READ rtspError NOTIFY formChanged)
    Q_PROPERTY(QString subRtspError READ subRtspError NOTIFY formChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY formChanged)
    Q_PROPERTY(bool canSave READ canSave NOTIFY formChanged)
    Q_PROPERTY(bool saving READ saving NOTIFY formChanged)
    Q_PROPERTY(QString errorText READ errorText NOTIFY formChanged)
    // "Recording" / "Can't record: the server is retrying" for the header.
    Q_PROPERTY(QString recordingNote READ recordingNote NOTIFY formChanged)

  public:
    explicit CameraFormViewModel(QObject* parent = nullptr);
    void setModel(CameraModel* model);

    QString cameraId() const { return m_id; }
    void setCameraId(const QString& id);
    bool hasCamera() const;
    QString title() const;
    QString subtitle() const;

    QString name() const { return m_edit.name; }
    void setName(const QString& v) { set(m_edit.name, v); }
    QString location() const { return m_edit.location; }
    void setLocation(const QString& v) { set(m_edit.location, v); }
    bool enabled() const { return m_edit.enabled; }
    void setEnabled(bool v) { set(m_edit.enabled, v); }
    QString rtspUrl() const { return m_edit.rtspUrl; }
    void setRtspUrl(const QString& v) { set(m_edit.rtspUrl, v); }
    QString subRtspUrl() const { return m_edit.subRtspUrl; }
    void setSubRtspUrl(const QString& v) { set(m_edit.subRtspUrl, v); }
    QString username() const { return m_edit.username; }
    void setUsername(const QString& v) { set(m_edit.username, v); }
    QString password() const { return m_password; }
    void setPassword(const QString& v) { set(m_password, v); }
    int liveStreamIndex() const { return m_edit.liveMain ? 1 : 0; }
    void setLiveStreamIndex(int v) { set(m_edit.liveMain, v == 1); }
    bool motionEnabled() const { return m_edit.motion; }
    void setMotionEnabled(bool v) { set(m_edit.motion, v); }
    int motionModeIndex() const { return m_edit.motionFull ? 1 : 0; }
    void setMotionModeIndex(int v) { set(m_edit.motionFull, v == 1); }
    int recordingIndex() const { return m_edit.recording ? 0 : 1; }
    void setRecordingIndex(int v) { set(m_edit.recording, v == 0); }
    int retentionIndex() const { return m_edit.retentionDays < 0 ? 0 : 1; }
    void setRetentionIndex(int v);
    int retentionDays() const { return m_edit.retentionDays < 0 ? m_lastDays : m_edit.retentionDays; }
    void setRetentionDays(int v);

    QString nameError() const;
    QString rtspError() const;
    QString subRtspError() const;
    bool dirty() const;
    bool canSave() const;
    bool saving() const { return m_pending > 0; }
    QString errorText() const { return m_error; }
    QString recordingNote() const;

    Q_INVOKABLE void save();
    Q_INVOKABLE void revert();

  signals:
    void cameraIdChanged();
    void formChanged();
    void saved();

  private:
    struct Values {
        QString name, location, rtspUrl, subRtspUrl, username;
        bool enabled = true, liveMain = false, motion = false, motionFull = false, recording = false;
        int retentionDays = -1; // -1: the server's default
        bool operator==(const Values& o) const {
            return name == o.name && location == o.location && rtspUrl == o.rtspUrl &&
                   subRtspUrl == o.subRtspUrl && username == o.username && enabled == o.enabled &&
                   liveMain == o.liveMain && motion == o.motion && motionFull == o.motionFull &&
                   recording == o.recording && retentionDays == o.retentionDays;
        }
    };
    template <typename T> void set(T& field, const T& value) {
        if (field == value)
            return;
        field = value;
        emit formChanged();
    }
    // Reads the camera's saved values; keepEdits leaves the form's edits.
    void load(bool keepEdits = false);
    void finishOne(const QString& error);
    static bool isRtsp(const QString& url);

    QPointer<CameraModel> m_model;
    QString m_id;
    Values m_saved;
    Values m_edit;
    QString m_password;
    QString m_error;
    // Days shown when switching from the default to own days.
    int m_lastDays = 30;
    int m_pending = 0;
    bool m_retentionKnown = false;
};
