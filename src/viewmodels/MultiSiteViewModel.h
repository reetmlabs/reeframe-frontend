// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class CoordinatorManager;
class SiteManager;
class TileLayoutModel;

// Multi-site actions: anything that reads or changes several sites in one
// step (the mixed-site grid today; later bulk settings or users, cross-site
// search or export, automations). Switching sites and per-site work are
// never limited.
//
// In direct mode an action is limited to 2 sites unless every site involved
// reports edition "pro" at GET /system/license. This is the one documented
// exception to "no license checks in the app": the app only acts on what the
// backends report and never decides an edition itself. A site that hasn't
// answered counts as not Pro. In Coordinator mode the Coordinator's answers
// decide, so nothing is limited here.
class MultiSiteViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MultiSite)
    QML_SINGLETON
    // The sites the mixed grid shows cameras of.
    Q_PROPERTY(QStringList gridSiteIds READ gridSiteIds WRITE setGridSiteIds NOTIFY gridChanged)
    // The grid's non-closable "Pro Feature, for testing only" label.
    Q_PROPERTY(bool gridLabelVisible READ gridLabelVisible NOTIFY gridChanged)
    Q_PROPERTY(QString labelText READ labelText CONSTANT)
    // The last refused action, shown where the user acted, with Learn more.
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY noticeChanged)

  public:
    static MultiSiteViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<MultiSiteViewModel>::get();
    }

    static constexpr int kDirectSiteLimit = 2;

    MultiSiteViewModel(SiteManager* sites, CoordinatorManager* coordinators,
                       QObject* parent = nullptr);

    QStringList gridSiteIds() const { return m_gridSiteIds; }
    void setGridSiteIds(const QStringList& ids);
    bool gridLabelVisible() const { return showsTestingLabel(m_gridSiteIds); }
    QString labelText() const;
    QString noticeText() const { return m_noticeText; }

    // What the site's backend reported at GET /system/license, or "".
    Q_INVOKABLE QString edition(const QString& siteId) const { return m_editions.value(siteId); }
    // Whether one action may involve all these sites.
    Q_INVOKABLE bool allows(const QStringList& siteIds) const;
    // Whether a step on these sites runs under the testing label.
    Q_INVOKABLE bool showsTestingLabel(const QStringList& siteIds) const;
    // Why allows(siteIds) is false, for the inline refusal.
    Q_INVOKABLE QString refusalFor(const QStringList& siteIds) const;

    // Adding a camera of siteId to the mixed grid. Refused (false, with the
    // notice set) past the limit.
    Q_INVOKABLE bool addToGrid(const QString& siteId);
    // The grid would show these sites after a change (a drop that adds or
    // replaces a camera). Applied when allowed; otherwise refused (false,
    // with the notice set) and the grid stays as it was.
    bool tryGrid(const QStringList& siteIds);
    // Keeps gridSiteIds equal to the sites the loaded layout shows.
    void followLayout(TileLayoutModel* layout);
    Q_INVOKABLE void dismissNotice();
    Q_INVOKABLE QString learnMoreUrl() const;
    Q_INVOKABLE void learnMore();

    // Asks every signed-in direct site for its edition again.
    Q_INVOKABLE void refreshEditions();

  signals:
    void gridChanged();
    void noticeChanged();
    void editionsChanged();

  private:
    static QStringList unique(const QStringList& ids);
    void setEdition(const QString& siteId, const QString& edition);

    SiteManager* m_sites;
    CoordinatorManager* m_coordinators;
    QHash<QString, QString> m_editions;
    QStringList m_gridSiteIds;
    QString m_noticeText;
};
