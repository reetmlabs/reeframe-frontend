// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QAbstractListModel>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class ExportModel;
class ShellViewModel;
class SiteManager;

// The events of the Events inbox, newest first, as the side panel lists
// them: what happened, on which camera, when, and whether someone has
// seen it.
class EventList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

  public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
        IconRole,
        SourceRole,
        TimeTextRole,
        SeenRole,
        SeenTextRole,
        ToneRole,
        SelectedRole,
    };

    explicit EventList(CameraModel* const* cameras, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setEvents(const QList<QJsonObject>& events);
    void append(const QList<QJsonObject>& events);
    void replace(const QJsonObject& event);
    void setSelectedId(const QString& id);
    QJsonObject at(int row) const { return m_events.value(row); }
    int indexOf(const QString& id) const;
    QList<QJsonObject> events() const { return m_events; }

    // Words and icons for an event, shared with the inspector.
    static QString titleOf(const QJsonObject& event);
    static QString iconOf(const QJsonObject& event);
    static QString toneOf(const QJsonObject& event);
    static QString timeText(const QJsonObject& event, bool full);
    QString sourceOf(const QJsonObject& event) const;

  private:
    CameraModel* const* m_cameras;
    QList<QJsonObject> m_events;
    QString m_selected;
};

// Events: the inbox of camera and system events of the active site.
// "Needs attention" shows the ones nobody has acknowledged yet. The list
// refreshes every few seconds while Events is open, unless paused. The
// selected event's details, acknowledging it, and its clip.
class EventsViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Events)
    QML_SINGLETON
    Q_PROPERTY(EventList* events READ events CONSTANT)
    // 0 needs attention, 1 all.
    Q_PROPERTY(int view READ view WRITE setView NOTIFY filterChanged)
    Q_PROPERTY(QString attentionText READ attentionText NOTIFY countChanged)
    Q_PROPERTY(int attentionCount READ attentionCount NOTIFY countChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(bool hasMore READ hasMore NOTIFY loadingChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY loadingChanged)
    // Filter: hour, today, yesterday or week; one camera or "" for all;
    // the type groups shown (motion, tamper, pipeline, system).
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY filterChanged)
    Q_PROPERTY(QVariantList ranges READ ranges CONSTANT)
    Q_PROPERTY(QString cameraFilter READ cameraFilter WRITE setCameraFilter NOTIFY filterChanged)
    Q_PROPERTY(QVariantList cameraChoices READ cameraChoices NOTIFY camerasChanged)
    Q_PROPERTY(QStringList types READ types NOTIFY filterChanged)
    Q_PROPERTY(QVariantList typeChoices READ typeChoices NOTIFY filterChanged)
    // [{kind, text}] chips under the view switch for the filters in use.
    Q_PROPERTY(QVariantList chips READ chips NOTIFY filterChanged)
    Q_PROPERTY(bool filtered READ filtered NOTIFY filterChanged)

    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(int selectedRow READ selectedRow NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedTitle READ selectedTitle NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedIcon READ selectedIcon NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedTone READ selectedTone NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedSource READ selectedSource NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedTime READ selectedTime NOTIFY selectionChanged)
    // [{label, value, tone}] rows of the inspector's detail.
    Q_PROPERTY(QVariantList selectedDetails READ selectedDetails NOTIFY selectionChanged)
    Q_PROPERTY(bool selectedSeen READ selectedSeen NOTIFY selectionChanged)
    // The camera to play, "" for a system event.
    Q_PROPERTY(QString playCameraId READ playCameraId NOTIFY selectionChanged)
    // A few seconds before the event, RFC 3339; where playback starts.
    Q_PROPERTY(QString playInstant READ playInstant NOTIFY playInstantChanged)
    Q_PROPERTY(bool canAcknowledge READ canAcknowledge NOTIFY selectionChanged)
    Q_PROPERTY(QString acknowledgeReason READ acknowledgeReason NOTIFY selectionChanged)
    Q_PROPERTY(bool canMarkAllSeen READ canMarkAllSeen NOTIFY countChanged)
    Q_PROPERTY(QString exportText READ exportText NOTIFY exportChanged)
    Q_PROPERTY(bool canSaveExport READ canSaveExport NOTIFY exportChanged)

  public:
    static EventsViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<EventsViewModel>::get();
    }

    EventsViewModel(SiteManager* sites, CameraModel* cameras, ShellViewModel* shell,
                    ExportModel* exports, QObject* parent = nullptr);

    EventList* events() { return &m_list; }
    int view() const { return m_view; }
    void setView(int view);
    int attentionCount() const { return m_attention; }
    QString attentionText() const;
    bool paused() const { return m_paused; }
    void setPaused(bool paused);
    bool loading() const { return m_loading; }
    bool hasMore() const { return !m_cursor.isEmpty(); }
    QString emptyText() const;
    QString range() const { return m_range; }
    void setRange(const QString& range);
    QVariantList ranges() const;
    QString cameraFilter() const { return m_camera; }
    void setCameraFilter(const QString& id);
    QVariantList cameraChoices() const;
    QStringList types() const { return m_types; }
    QVariantList typeChoices() const;
    QVariantList chips() const;
    bool filtered() const;

    bool hasSelection() const { return !m_selected.isEmpty(); }
    int selectedRow() const;
    QString selectedTitle() const;
    QString selectedIcon() const;
    QString selectedTone() const;
    QString selectedSource() const;
    QString selectedTime() const;
    QVariantList selectedDetails() const;
    bool selectedSeen() const;
    QString playCameraId() const;
    QString playInstant() const { return m_playInstant; }
    bool canAcknowledge() const;
    QString acknowledgeReason() const;
    bool canMarkAllSeen() const;
    QString exportText() const;
    bool canSaveExport() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void select(int row);
    Q_INVOKABLE void selectNext();
    Q_INVOKABLE void selectPrevious();
    // Plays the selected event again from its start.
    Q_INVOKABLE void replay();
    // Opens Events with this event (from GET /events) selected and playing,
    // such as from an alert's Play.
    Q_INVOKABLE void showEvent(const QVariantMap& event);
    Q_INVOKABLE void toggleType(const QString& type);
    // Removes one chip's filter: range, camera or types.
    Q_INVOKABLE void clearFilter(const QString& kind);
    Q_INVOKABLE void resetFilters();
    Q_INVOKABLE void acknowledge(const QString& note);
    Q_INVOKABLE void markAllSeen();
    Q_INVOKABLE void exportClip();
    Q_INVOKABLE void saveExport();

  signals:
    void filterChanged();
    void countChanged();
    void pausedChanged();
    void loadingChanged();
    void camerasChanged();
    void selectionChanged();
    void playInstantChanged();
    void exportChanged();
    void toast(const QString& message);

  private:
    BackendClient* client() const;
    bool active() const;
    void watchClient();
    void updatePolling();
    QString query(bool attentionOnly, const QString& cursor, int limit) const;
    QStringList serverTypes() const;
    void fetchCount();
    void setSelected(const QJsonObject& event);
    void setLoading(bool loading);

    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    CameraModel* m_camerasRaw = nullptr;
    QPointer<ShellViewModel> m_shell;
    QPointer<ExportModel> m_exports;
    QPointer<BackendClient> m_client;
    EventList m_list;
    QTimer m_poll;
    int m_view = 0;
    int m_attention = 0;
    bool m_attentionMore = false;
    bool m_paused = false;
    bool m_loading = false;
    QString m_cursor;
    QString m_range = QStringLiteral("today");
    QString m_camera;
    QStringList m_types;
    QJsonObject m_selected;
    QString m_playInstant;
    // Answers to an older query are dropped.
    int m_generation = 0;
    QString m_exportEventId;
};
