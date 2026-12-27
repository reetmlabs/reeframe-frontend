// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class CameraModel;
class ExportJobs;
class ExportModel;
class LayoutSitesViewModel;
class SiteFacts;
class ShellViewModel;
class SiteManager;
class VideoSinkRegistry;

// What the status bar says. Each item has a text and a state ("ok",
// "warning", "danger" or "" for neutral), and is shown only when it matters.
class StatusInfoViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(StatusInfo)
    QML_SINGLETON
    Q_PROPERTY(QString siteText READ siteText NOTIFY siteChanged)
    Q_PROPERTY(QString siteState READ siteState NOTIFY siteChanged)
    // In Live with a layout that mixes sites the item sums up the layout's
    // sites ("world") and opens "Sites in this layout"; otherwise it names
    // the active site and opens Sites.
    Q_PROPERTY(QString siteIcon READ siteIcon NOTIFY siteChanged)
    Q_PROPERTY(QString siteCommand READ siteCommand NOTIFY siteChanged)
    Q_PROPERTY(QString recordingText READ recordingText NOTIFY camerasChanged)
    Q_PROPERTY(QString recordingState READ recordingState NOTIFY camerasChanged)
    Q_PROPERTY(QString streamsText READ streamsText NOTIFY streamsChanged)
    // Free recording space: the active site's ("1.4 TB free"), or in Live
    // with a mixed layout the site with the least ("Shop 80 GB free").
    // Empty while no site reports its storage.
    Q_PROPERTY(QString diskText READ diskText NOTIFY diskChanged)
    // "ok", "warning" under 15 % free, "danger" under 5 %.
    Q_PROPERTY(QString diskState READ diskState NOTIFY diskChanged)
    // The Jobs item: shown while this session has exports (any in Jobs, or a
    // Recordings panel export running); it opens the Jobs popup, or Live for
    // a Recordings panel export alone.
    Q_PROPERTY(bool exportRunning READ exportRunning NOTIFY exportChanged)
    Q_PROPERTY(QString exportText READ exportText NOTIFY exportChanged)
    Q_PROPERTY(QString exportCommand READ exportCommand NOTIFY exportChanged)
    Q_PROPERTY(QString clockText READ clockText NOTIFY clockChanged)

  public:
    // Live tiles beyond this show a still image instead of video.
    static constexpr int kMaxStreams = 32;

    static StatusInfoViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<StatusInfoViewModel>::get();
    }

    StatusInfoViewModel(SiteManager* sites, CameraModel* cameras, VideoSinkRegistry* sinks,
                        ExportModel* exports, QObject* parent = nullptr);

    QString siteText() const;
    QString siteState() const;
    QString siteIcon() const;
    QString siteCommand() const;

    // The layout's sites, for the items above while Live shows a layout that
    // mixes sites. Recording then covers those sites too.
    void setLayoutSites(LayoutSitesViewModel* layoutSites, ShellViewModel* shell);
    void setSiteFacts(SiteFacts* facts);
    void setJobs(ExportJobs* jobs);
    QString exportCommand() const;
    QString diskText() const;
    QString diskState() const;
    // "80 GB", "1.4 TB".
    static QString formatBytes(qint64 bytes);
    QString recordingText() const;
    QString recordingState() const;
    QString streamsText() const;
    bool exportRunning() const;
    QString exportText() const;
    QString clockText() const;

    // For tests: counts the enabled cameras and those recording.
    int enabledCameras() const { return m_enabled; }
    int recordingCameras() const { return m_recording; }

  signals:
    void siteChanged();
    void camerasChanged();
    void streamsChanged();
    void exportChanged();
    void clockChanged();
    void diskChanged();

  private:
    void countCameras();
    // Live shows a layout that mixes sites.
    bool layoutScope() const;
    void scheduleClock();

    QPointer<SiteManager> m_sites;
    QPointer<CameraModel> m_cameras;
    QPointer<VideoSinkRegistry> m_sinks;
    QPointer<ExportModel> m_exports;
    QPointer<LayoutSitesViewModel> m_layoutSites;
    QPointer<ShellViewModel> m_shell;
    QPointer<SiteFacts> m_facts;
    QPointer<ExportJobs> m_jobs;
    // The site Disk speaks for, "" when none reports its storage.
    QString diskSite() const;
    QTimer m_clock;
    int m_enabled = 0;
    int m_recording = 0;
};
