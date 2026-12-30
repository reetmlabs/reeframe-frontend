// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "ApiTypes.h"
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class SiteManager;

// The cameras of every site other than the active one, each fetched through
// that site's own client and session, for the camera tree and for tiles of
// a layout that mixes sites. The active site's cameras stay in CameraModel.
// A site without a camera list yet (signed out, offline, loading, none) has
// one row with an empty cameraId that says why.
class SiteCameraDirectory : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(SiteCameras)
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool hasOtherSites READ hasOtherSites NOTIFY countChanged)
    // {siteId: name} of the listed sites, for the camera tree's site rows.
    Q_PROPERTY(QVariantMap siteNames READ siteNames NOTIFY countChanged)
    // The row global search chose, briefly highlighted, or -1.
    Q_PROPERTY(int revealedRow READ revealedRow NOTIFY revealedRowChanged)

  public:
    static SiteCameraDirectory* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<SiteCameraDirectory>::get();
    }

    enum Role {
        SiteIdRole = Qt::UserRole + 1,
        SiteNameRole,
        // "ready", "loading", "signedOut" or "offline".
        SiteStateRole,
        // Why the site lists no camera, "" on a camera row.
        SiteStateTextRole,
        CameraIdRole,
        CameraNameRole,
        CameraLocationRole,
        CameraRecordingRole,
        // True on the row global search just chose.
        RevealedRole,
    };
    Q_ENUM(Role)

    explicit SiteCameraDirectory(SiteManager* sites, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool hasOtherSites() const { return !m_blocks.isEmpty(); }
    // Every listed camera for global search: [{siteId, cameraId, name, siteName}].
    QVariantList searchableEntries() const {
        QVariantList out;
        for (const Block& block : m_blocks)
            for (const CameraDto& cam : block.cameras)
                out.append(QVariantMap{{QStringLiteral("siteId"), block.siteId},
                                       {QStringLiteral("cameraId"), cam.id},
                                       {QStringLiteral("name"), cam.name},
                                       {QStringLiteral("siteName"), block.name}});
        return out;
    }
    QVariantMap siteNames() const {
        QVariantMap names;
        for (const Block& block : m_blocks)
            names.insert(block.siteId, block.name);
        return names;
    }

    // Same keys as CameraModel::cameraById, empty when the camera isn't known.
    Q_INVOKABLE QVariantMap camera(const QString& siteId, const QString& cameraId) const;
    // As SiteStateRole, "" for a site not listed here.
    Q_INVOKABLE QString siteState(const QString& siteId) const;
    // How many of siteId's cameras are enabled and recording; false while the
    // site has no camera list (signed out, offline, loading).
    bool recordingCounts(const QString& siteId, int* enabled, int* recording) const;
    // Global search chose a camera: if the key (see CameraKey.h) names one of
    // these cameras, its row becomes revealedRow for a moment. False for an
    // active-site camera or one not listed.
    Q_INVOKABLE bool reveal(const QString& key);
    int revealedRow() const { return m_revealedRow; }
    static constexpr int kRevealMs = 1500;

    // Fetches every listed site's cameras again.
    Q_INVOKABLE void refresh();

    // The sub (tile) or main restream of a camera on siteId, through that
    // site's client.
    void startRestream(const QString& siteId, const QString& cameraId, bool sub);
    void stopRestream(const QString& siteId, const QString& cameraId, bool sub);
    // Starts or stops recording a camera on siteId, through that site's client.
    void setRecording(const QString& siteId, const QString& cameraId, bool on);

    // Test-only: a site with cameras, as if fetched; and a restream URL.
    Q_INVOKABLE void insertTestCamera(const QString& siteId, const QString& siteName,
                                      const QString& cameraId, const QString& cameraName);
    Q_INVOKABLE void setRestreamUrlForTest(const QString& siteId, const QString& cameraId,
                                           const QString& url);
    Q_INVOKABLE void clearTestCameras();

  signals:
    void countChanged();
    void camerasChanged(const QString& siteId);
    void restreamStateChanged(const QString& siteId, const QString& cameraId, const QString& url,
                              bool sub);
    void restreamStartFailed(const QString& siteId, const QString& cameraId, bool sub);
    void recordingStateChanged(const QString& siteId, const QString& cameraId, bool recording);
    // The site's backend came back after an error: its streams need asking again.
    void backendRecovered(const QString& siteId);
    void revealedRowChanged();

  private:
    struct Block {
        QString siteId;
        QString name;
        QString state;
        QList<CameraDto> cameras;
        QPointer<BackendClient> client;
        QList<QMetaObject::Connection> connections;
        bool wasDown = false;
        // Added by insertTestCamera, kept across syncs.
        bool forTest = false;
    };
    struct Row {
        int block = 0;
        int camera = -1;
    };

    void sync();
    void fetch(const QString& siteId);
    void rebuildRows();
    int blockIndex(const QString& siteId) const;
    CameraDto* find(const QString& siteId, const QString& cameraId);
    const CameraDto* find(const QString& siteId, const QString& cameraId) const;
    void setState(const QString& siteId, const QString& state);
    static QString stateText(const Block& block);
    void setRevealedRow(int row);

    SiteManager* m_sites;
    QList<Block> m_blocks;
    QList<Row> m_rows;
    QTimer m_refreshTimer;
    QTimer m_revealTimer;
    int m_revealedRow = -1;
};
