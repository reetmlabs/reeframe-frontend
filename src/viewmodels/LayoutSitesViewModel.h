// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QDateTime>
#include <QHash>
#include <QVariantList>
#include <QMetaObject>
#include <QPointer>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class CommandRegistry;
class CoordinatorManager;
class SiteCameraDirectory;
class SiteManager;
class SiteFacts;
class TileLayoutModel;

// The sites of the layout on the grid, for a layout that mixes sites: one
// row per site with its state, how it is reached and who is signed in. Feeds
// the status bar's summary, the "Sites in this layout" popup and the "Sign in
// to the sites in this layout" dialog, which signs in to each site through
// its own client (direct mode) or once to the Coordinator.
class LayoutSitesViewModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(LayoutSites)
    QML_SINGLETON
    // The layout shows cameras of more than one site.
    Q_PROPERTY(bool mixed READ mixed NOTIFY summaryChanged)
    // "3 sites in this layout · 1 needs sign-in · 1 offline".
    Q_PROPERTY(QString summaryText READ summaryText NOTIFY summaryChanged)
    // A site of the layout can't show video right now.
    Q_PROPERTY(bool attention READ attention NOTIFY summaryChanged)
    Q_PROPERTY(int signInCount READ signInCount NOTIFY summaryChanged)
    Q_PROPERTY(bool popupOpen READ popupOpen NOTIFY popupChanged)
    Q_PROPERTY(bool signInOpen READ signInOpen NOTIFY signInChanged)
    // Site banners above the grid, one per site of the layout with a
    // problem, at most two: [{siteId, icon, tone, text, action, actionText}],
    // action "signIn", "retry" or "". moreText is "+1 more" past two.
    Q_PROPERTY(QVariantList banners READ banners NOTIFY summaryChanged)
    Q_PROPERTY(QString moreText READ moreText NOTIFY summaryChanged)
    // In Coordinator mode one sign-in covers every site.
    Q_PROPERTY(bool coordinatorMode READ coordinatorMode NOTIFY summaryChanged)

  public:
    static LayoutSitesViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<LayoutSitesViewModel>::get();
    }

    enum Role {
        SiteIdRole = Qt::UserRole + 1,
        SiteNameRole,
        // "ready", "signedOut", "offline", "proRequired" or "removed".
        SiteStateRole,
        SiteStateTextRole,
        // "3 tiles", how many tiles of the layout show this site's cameras.
        SiteTilesTextRole,
        // "Direct" or "Through Coordinator".
        SitePathRole,
        // "Signed in as ana", or "".
        SiteSignedInRole,
        SiteActiveRole,
        SiteCanSignInRole,
        SiteCanRetryRole,
        SiteBusyRole,
        SiteErrorRole,
        // The state's icon name and tone ("ok", "warning" or "danger").
        SiteIconRole,
        SiteToneRole,
        // The site badge.
        SiteCodeRole,
        SiteColorRole,
        // "Depot East · active site" and "3 tiles · Direct · Signed in as ana".
        SiteTitleRole,
        SiteDetailsRole,
    };
    Q_ENUM(Role)

    LayoutSitesViewModel(TileLayoutModel* layout, SiteManager* sites,
                         SiteCameraDirectory* siteCameras, CoordinatorManager* coordinators,
                         CommandRegistry* commands, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool mixed() const;
    QString summaryText() const;
    bool attention() const;
    int signInCount() const;
    bool popupOpen() const { return m_popupOpen; }
    bool signInOpen() const { return m_signInOpen; }
    bool coordinatorMode() const;
    QVariantList banners() const;
    QString moreText() const;
    static constexpr int kMaxBanners = 2;

    // The state of one site, as in SiteStateRole.
    Q_INVOKABLE QString siteState(const QString& siteId) const;

    // Recording across the layout's other sites: their enabled cameras, how
    // many record, and how many sites can't tell (signed out or offline).
    struct Recording {
        int enabled = 0;
        int recording = 0;
        int unknownSites = 0;
    };
    Recording otherSitesRecording() const;
    // The sites the current layout's tiles come from, the active one first.
    QStringList layoutSites() const;
    void setSiteFacts(SiteFacts* facts);

    Q_INVOKABLE void openPopup();
    Q_INVOKABLE void closePopup();
    // With a siteId that isn't in the layout (from the camera tree), the
    // dialog lists that site too.
    Q_INVOKABLE void openSignIn(const QString& siteId = {});
    // "Skip for now": tiles of signed-out sites stay signed out.
    Q_INVOKABLE void closeSignIn();
    Q_INVOKABLE void signIn(const QString& siteId, const QString& username,
                            const QString& password);
    // A banner's button: Sign in for a signed-out site, Retry now for an
    // offline one.
    Q_INVOKABLE void runBannerAction(const QString& siteId);
    // Checks an offline site again and fetches its cameras.
    Q_INVOKABLE void retry(const QString& siteId);

  signals:
    void summaryChanged();
    void popupChanged();
    void signInChanged();

  private:
    void rebuild();
    void refreshStates();
    void watchClients();
    QStringList listedSites() const;
    int tileCount(const QString& siteId) const;
    QString stateText(const QString& siteId, const QString& state) const;
    // The layout's sites with a problem, in listing order.
    QStringList troubledSites() const;
    void setBusy(const QString& siteId, bool busy, const QString& error = {});

    QPointer<TileLayoutModel> m_layout;
    QPointer<SiteManager> m_sites;
    QPointer<SiteCameraDirectory> m_siteCameras;
    QPointer<CoordinatorManager> m_coordinators;
    QStringList m_rows;
    // A site added to the sign-in dialog from the camera tree.
    QString m_extraSite;
    bool m_popupOpen = false;
    bool m_signInOpen = false;
    // When each site was first seen offline, for "offline since 09:12".
    QHash<QString, QDateTime> m_offlineSince;
    QPointer<SiteFacts> m_facts;
    QHash<QString, bool> m_busy;
    QHash<QString, QString> m_errors;
    QList<QMetaObject::Connection> m_clientConnections;
    QMetaObject::Connection m_coordinatorFailure;
};
