// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class CoordinatorManager;
class SiteManager;
struct ApiError;

// The Sites area: adding a site in the current connection mode, registering
// one on the Coordinator, and opening a site. The app never decides which
// sites are Pro: a site the Coordinator marks pro_required opens the Pro
// explanation instead of its cameras, and a register the Coordinator refuses
// shows its message where the user clicked.
class SitesViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Sites)
    QML_SINGLETON
    Q_PROPERTY(bool coordinatorMode READ coordinatorMode NOTIFY modeChanged)
    // Direct mode: always. Coordinator mode: once signed in.
    Q_PROPERTY(bool canAddSite READ canAddSite NOTIFY modeChanged)
    // The Coordinator a new site is registered on, as its address.
    Q_PROPERTY(QString coordinatorUrl READ coordinatorUrl NOTIFY modeChanged)

    // Whether the register dialog is showing.
    Q_PROPERTY(bool registerOpen READ registerOpen NOTIFY registerChanged)
    Q_PROPERTY(bool registering READ registering NOTIFY registerChanged)
    // The Coordinator's refusal of the last register. registerNoticePro: it
    // was pro_required.
    Q_PROPERTY(QString registerNoticeText READ registerNoticeText NOTIFY registerChanged)
    Q_PROPERTY(bool registerNoticePro READ registerNoticePro NOTIFY registerChanged)
    // The refusal carried a Learn more link (the Coordinator sends one only
    // when it is configured with one); without it there is no link.
    Q_PROPERTY(bool canLearnMore READ canLearnMore NOTIFY registerChanged)

    // The site opened last, when the Coordinator marks it pro_required.
    Q_PROPERTY(bool proSiteOpen READ proSiteOpen NOTIFY proSiteChanged)
    Q_PROPERTY(QString proSiteName READ proSiteName NOTIFY proSiteChanged)
    Q_PROPERTY(QString proSiteText READ proSiteText NOTIFY proSiteChanged)

  public:
    static SitesViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<SitesViewModel>::get();
    }

    SitesViewModel(SiteManager* sites, CoordinatorManager* coordinators,
                   QObject* parent = nullptr);

    bool coordinatorMode() const;
    bool canAddSite() const;
    QString coordinatorUrl() const;

    bool registerOpen() const { return m_registerOpen; }
    bool registering() const { return m_registering; }
    QString registerNoticeText() const { return m_noticeText; }
    bool registerNoticePro() const { return m_noticePro; }

    bool proSiteOpen() const { return !m_proSiteId.isEmpty(); }
    QString proSiteName() const;
    QString proSiteText() const;

    // A site the Coordinator opens becomes the active site; one it marks
    // pro_required opens the Pro explanation.
    Q_INVOKABLE void openSite(const QString& siteId);
    Q_INVOKABLE void closeProSite();

    // Opens the register dialog, clear of what the last register left.
    Q_INVOKABLE void beginRegistration();
    Q_INVOKABLE void closeRegistration();
    // POST /sites on the Coordinator. Success closes the dialog, emits
    // siteRegistered and reloads the site list; a refusal sets the notice.
    Q_INVOKABLE void registerSite(const QString& name, const QString& url);
    Q_INVOKABLE void dismissRegisterNotice();

    // The Coordinator's Learn more link, empty when it sent none.
    QString learnMoreUrl() const { return m_noticeLink; }
    bool canLearnMore() const { return !m_noticeLink.isEmpty(); }
    Q_INVOKABLE void learnMore();

  signals:
    void modeChanged();
    void registerChanged();
    void proSiteChanged();
    void siteRegistered(const QString& name);

  private:
    void showNotice(const QString& text, bool pro, const QString& link = {});
    void setRegistering(bool registering);
    void checkProSite();

    SiteManager* m_sites;
    CoordinatorManager* m_coordinators;
    bool m_registerOpen = false;
    bool m_registering = false;
    QString m_noticeText;
    bool m_noticePro = false;
    QString m_noticeLink;
    QString m_proSiteId;
};
