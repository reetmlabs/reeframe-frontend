// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include "TimeRangePickerModel.h"
#include "TreeListModel.h"
#include <QAbstractListModel>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class CommandRegistry;
class ExportJobs;
class ShellViewModel;
class SiteManager;

// One lane per camera searched: where it has recordings and where its
// events are, as fractions of the time range, for drawing.
class SearchLanes : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS

  public:
    enum Roles { CameraIdRole = Qt::UserRole + 1, NameRole, SpansRole, MarkersRole, PreviewRole };
    struct Lane {
        QString cameraId, name;
        QList<std::pair<qint64, qint64>> spans; // ms since the epoch
        QVariantList markers;                   // [{fraction, tone, title}]
    };

    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setLanes(const QList<Lane>& lanes, qint64 start, qint64 end);
    void setPreview(const QString& cameraId);
    const QList<Lane>& lanes() const { return m_lanes; }

  private:
    QList<Lane> m_lanes;
    qint64 m_start = 0;
    qint64 m_end = 1;
    QString m_preview;
};

// Search: recordings of several cameras over a time range, one lane each
// with their events; a cursor that the preview plays from; an in and out
// range that is exported, one file per camera.
class SearchViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Search)
    QML_SINGLETON
    Q_PROPERTY(TimeRangePickerModel* range READ range CONSTANT)
    Q_PROPERTY(QString rangeText READ rangeText NOTIFY windowChanged)
    Q_PROPERTY(QString preset READ preset NOTIFY windowChanged)
    // The custom range picker is open; applying a range closes it.
    Q_PROPERTY(bool pickerOpen READ pickerOpen WRITE setPickerOpen NOTIFY pickerOpenChanged)
    Q_PROPERTY(TreeListModel* cameras READ cameras CONSTANT)
    Q_PROPERTY(QString camerasText READ camerasText NOTIFY lanesChanged)
    Q_PROPERTY(QVariantList typeChoices READ typeChoices NOTIFY typesChanged)
    Q_PROPERTY(SearchLanes* lanes READ lanes CONSTANT)
    // [{fraction, text}] for the time scale above the lanes.
    Q_PROPERTY(QVariantList ticks READ ticks NOTIFY windowChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY lanesChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY lanesChanged)

    Q_PROPERTY(double cursorFraction READ cursorFraction NOTIFY cursorChanged)
    Q_PROPERTY(QString cursorText READ cursorText NOTIFY cursorChanged)
    Q_PROPERTY(QString previewCameraId READ previewCameraId NOTIFY cursorChanged)
    Q_PROPERTY(QString previewName READ previewName NOTIFY cursorChanged)
    // Where the preview plays from, RFC 3339; a new one is a seek.
    Q_PROPERTY(QString previewInstant READ previewInstant NOTIFY previewInstantChanged)
    Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)

    Q_PROPERTY(bool hasIn READ hasIn NOTIFY clipChanged)
    Q_PROPERTY(bool hasOut READ hasOut NOTIFY clipChanged)
    Q_PROPERTY(double inFraction READ inFraction NOTIFY clipChanged)
    Q_PROPERTY(double outFraction READ outFraction NOTIFY clipChanged)
    Q_PROPERTY(QString inText READ inText NOTIFY clipChanged)
    Q_PROPERTY(QString outText READ outText NOTIFY clipChanged)
    // "3 cameras, 8 min 24 s".
    Q_PROPERTY(QString clipText READ clipText NOTIFY clipChanged)
    // [{cameraId, name}] cameras with recordings in the clip.
    Q_PROPERTY(QVariantList clipCameras READ clipCameras NOTIFY clipChanged)
    Q_PROPERTY(bool canExport READ canExport NOTIFY clipChanged)
    Q_PROPERTY(QString exportText READ exportText NOTIFY clipChanged)
    Q_PROPERTY(QString exportReason READ exportReason NOTIFY clipChanged)

  public:
    static SearchViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<SearchViewModel>::get();
    }

    SearchViewModel(SiteManager* sites, CameraModel* cameras, ShellViewModel* shell,
                    CommandRegistry* commands, ExportJobs* jobs, QObject* parent = nullptr);

    TimeRangePickerModel* range() const { return m_range; }
    QString rangeText() const;
    QString preset() const;
    bool pickerOpen() const { return m_pickerOpen; }
    void setPickerOpen(bool open);
    TreeListModel* cameras() const { return m_tree; }
    QString camerasText() const;
    QVariantList typeChoices() const;
    SearchLanes* lanes() { return &m_lanes; }
    QVariantList ticks() const;
    bool loading() const { return m_loading; }
    QString emptyText() const;

    double cursorFraction() const { return fractionOf(m_cursor); }
    QString cursorText() const;
    QString previewCameraId() const { return m_preview; }
    QString previewName() const;
    QString previewInstant() const { return m_previewInstant; }
    bool playing() const { return m_playing; }
    void setPlaying(bool playing);

    bool hasIn() const { return m_in > 0; }
    bool hasOut() const { return m_out > 0; }
    double inFraction() const { return fractionOf(m_in); }
    double outFraction() const { return fractionOf(m_out); }
    QString inText() const;
    QString outText() const;
    QString clipText() const;
    QVariantList clipCameras() const;
    bool canExport() const;
    QString exportText() const;
    QString exportReason() const;

    // A quick range: last1h, today, yesterday.
    Q_INVOKABLE void choosePreset(const QString& id);
    Q_INVOKABLE void toggleType(const QString& type);
    Q_INVOKABLE void reload();
    // A click on a lane: the preview shows that camera from there.
    Q_INVOKABLE void seekAt(double fraction, int lane);
    // A drag across the lanes marks that range.
    Q_INVOKABLE void markRange(double from, double to);
    Q_INVOKABLE void markIn();
    Q_INVOKABLE void markOut();
    Q_INVOKABLE void clearMarks();
    Q_INVOKABLE void exportClip();
    Q_INVOKABLE void togglePlay() { setPlaying(!m_playing); }

  signals:
    void windowChanged();
    void pickerOpenChanged();
    void lanesChanged();
    void typesChanged();
    void cursorChanged();
    void previewInstantChanged();
    void playingChanged();
    void clipChanged();
    void toast(const QString& message);

  private:
    BackendClient* client() const;
    bool active() const;
    void rebuildTree();
    void onCommand(const QString& id);
    void setCursor(qint64 ms);
    double fractionOf(qint64 ms) const;
    qint64 msAt(double fraction) const;
    static QString clock(qint64 ms, bool seconds);
    void updateCommands();

    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    QPointer<ShellViewModel> m_shell;
    QPointer<CommandRegistry> m_commands;
    QPointer<ExportJobs> m_jobs;
    TimeRangePickerModel* m_range;
    TreeListModel* m_tree;
    SearchLanes m_lanes;
    QStringList m_types;
    qint64 m_start = 0;
    qint64 m_end = 0;
    qint64 m_cursor = 0;
    qint64 m_in = 0;
    qint64 m_out = 0;
    QString m_preview;
    QString m_previewInstant;
    bool m_playing = false;
    bool m_pickerOpen = false;
    bool m_loading = false;
    QString m_error;
    int m_generation = 0;
};
