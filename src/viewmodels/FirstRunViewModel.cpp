// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "FirstRunViewModel.h"
#include "BackendClient.h"
#include "CameraModel.h"
#include "ConnectionViewModel.h"
#include "CoordinatorManager.h"
#include "ShellViewModel.h"
#include "SiteManager.h"
#include "TileLayoutModel.h"
#include <QUrl>

FirstRunViewModel::FirstRunViewModel(SiteManager* sites, CoordinatorManager* coordinators, QObject* parent)
    : QObject(parent), m_sites(sites), m_coordinators(coordinators) {
    connect(&m_discovery, &CameraDiscoveryViewModel::stateChanged, this, [this] {
        // An add that failed, such as a camera refusing its login, is shown
        // by the form; Continue works again.
        if (m_busy && m_step == 2 && !m_discovery.busy() && !m_discovery.errorText().isEmpty())
            m_busy = false;
        emit changed();
    });
    if (m_sites) {
        connect(m_sites, &SiteManager::testConnectionResult, this, [this](bool ok, const QString& version) {
            if (!m_busy || m_step != 0)
                return;
            m_busy = false;
            m_testOk = ok;
            m_testedUrl = normalised(m_serverUrl);
            const bool untrusted = !ok && !m_sites->testFingerprint().isEmpty();
            m_testText = ok          ? tr("Reeframe %1 found").arg(version)
                         : untrusted ? tr("A server answers. Check its certificate below.")
                                     : tr("No Reeframe server answers at this address.");
            m_testTone = ok ? QStringLiteral("ok") : untrusted ? QStringLiteral("warning") : QStringLiteral("danger");
            emit changed();
            if (ok && std::exchange(m_continueAfterTest, false))
                connectServer();
            // Continue goes on once the server is trusted.
            if (!untrusted)
                m_continueAfterTest = false;
        });
        connect(m_sites, &SiteManager::testFingerprintChanged, this, &FirstRunViewModel::changed);
        // A site added elsewhere, such as in Sites, ends first run.
        connect(m_sites, &SiteManager::countChanged, this, [this] {
            if (m_running && !m_adding && m_siteId.isEmpty() && m_sites->rowCount() > 0) {
                m_running = false;
                emit changed();
            }
        });
    }
    start();
}

BackendClient* FirstRunViewModel::client() const {
    return m_sites && !m_siteId.isEmpty() ? m_sites->clientForSite(m_siteId) : nullptr;
}

QStringList FirstRunViewModel::steps() const {
    return {tr("Connect"), tr("Account"), tr("Cameras"), tr("Done")};
}

void FirstRunViewModel::start() {
    if ((m_sites && m_sites->rowCount() > 0) || (m_coordinators && m_coordinators->isCoordinatorMode()))
        return;
    m_running = true;
    m_siteId.clear();
    m_step = 0;
    m_error.clear();
    m_testText.clear();
    m_testOk = false;
    emit changed();
}

void FirstRunViewModel::setStep(int step) {
    m_step = step;
    m_error.clear();
    m_busy = false;
    emit changed();
    if (step == 2) {
        // Made before the app's singletons were set: give it them now.
        m_discovery.setServices(m_sites, QmlInstance<CameraModel>::find());
        m_discovery.start();
    }
}

void FirstRunViewModel::setConnectMode(const QString& mode) {
    if (m_connectMode == mode)
        return;
    m_connectMode = mode;
    m_error.clear();
    emit changed();
}

void FirstRunViewModel::setServerUrl(const QString& url) {
    if (m_serverUrl == url)
        return;
    m_serverUrl = url;
    m_testText.clear();
    m_testOk = false;
    emit changed();
}

void FirstRunViewModel::setCoordinatorUrl(const QString& url) {
    if (m_coordinatorUrl == url)
        return;
    m_coordinatorUrl = url;
    emit changed();
}

QString FirstRunViewModel::normalised(const QString& url) { return SiteManager::normalisedUrl(url); }

bool FirstRunViewModel::canContinue() const {
    if (m_busy)
        return false;
    switch (m_step) {
    case 0:
        return m_connectMode == QLatin1String("coordinator") ? !m_coordinatorUrl.trimmed().isEmpty()
                                                             : QUrl(normalised(m_serverUrl)).isValid() &&
                                                                   !m_serverUrl.trimmed().isEmpty();
    case 2:
        return true;
    default:
        return true;
    }
}

QString FirstRunViewModel::continueText() const {
    if (m_step == 2)
        return m_discovery.checkedCount() > 0 ? m_discovery.addText() : tr("Continue without cameras");
    if (m_step == 3)
        return tr("Open Live");
    return tr("Continue");
}

QString FirstRunViewModel::siteName() const { return m_sites && !m_siteId.isEmpty() ? m_sites->siteName(m_siteId) : QString(); }

QString FirstRunViewModel::doneText() const {
    if (m_addedCameras == 0)
        return tr("You can add cameras any time in Cameras.");
    return m_addedCameras == 1 ? tr("1 camera added. A first layout with it opens in Live.")
                               : tr("%1 cameras added. A first layout with them opens in Live.").arg(m_addedCameras);
}

QString FirstRunViewModel::fingerprint() const {
    return m_step == 0 && m_sites && !m_testOk ? m_sites->testFingerprint() : QString();
}

QString FirstRunViewModel::fingerprintText() const { return BackendClient::unknownServerText(); }

void FirstRunViewModel::trustServer() {
    if (fingerprint().isEmpty())
        return;
    m_busy = true;
    m_testText = tr("Testing");
    m_testTone = QStringLiteral("muted");
    emit changed();
    m_sites->trustTestedServer();
}

void FirstRunViewModel::test() {
    if (!m_sites || m_serverUrl.trimmed().isEmpty())
        return;
    m_busy = true;
    m_testText = tr("Testing");
    m_testTone = QStringLiteral("muted");
    emit changed();
    m_sites->testConnection(normalised(m_serverUrl));
}

void FirstRunViewModel::connectServer() {
    const QString url = normalised(m_serverUrl);
    const QString host = QUrl(url).host();
    m_adding = true;
    m_siteId = m_sites->addSite(host.isEmpty() ? tr("My site") : host);
    m_adding = false;
    m_sites->addNode(m_siteId, url);
    m_sites->setActiveSiteIndex(m_sites->siteIndexById(m_siteId));
    if (BackendClient* c = client()) {
        connect(c, &BackendClient::sessionChanged, this, [this, c] {
            if (m_step == 1 && c->hasSession())
                setStep(2);
        });
        connect(c, &BackendClient::setupTokenNeededChanged, this, &FirstRunViewModel::changed);
        connect(c, &BackendClient::signInFailed, this, [this](const QString& message) {
            if (m_step != 1)
                return;
            m_busy = false;
            m_error = message;
            emit changed();
        });
    }
    setStep(1);
}

void FirstRunViewModel::next() {
    if (!canContinue())
        return;
    if (m_step == 0) {
        if (m_connectMode == QLatin1String("coordinator")) {
            auto* connection = QmlInstance<ConnectionViewModel>::find();
            if (!connection || !connection->addCoordinator(normalised(m_coordinatorUrl))) {
                m_error = tr("This Coordinator address can't be used.");
                emit changed();
                return;
            }
            // The Coordinator's own sign-in opens next.
            finish();
            return;
        }
        if (m_testOk && m_testedUrl == normalised(m_serverUrl)) {
            connectServer();
        } else {
            m_continueAfterTest = true;
            test();
        }
    } else if (m_step == 2) {
        if (m_discovery.checkedCount() == 0) {
            setStep(3);
            return;
        }
        m_busy = true;
        emit changed();
        const int ticked = m_discovery.checkedCount();
        connect(&m_discovery, &CameraDiscoveryViewModel::finished, this, [this, ticked](const QString&) {
            m_addedCameras = ticked;
            setStep(3);
        }, Qt::SingleShotConnection);
        m_discovery.add();
    } else if (m_step == 3) {
        buildLayout();
        finish();
    }
}

void FirstRunViewModel::back() {
    if (m_step == 2)
        setStep(1);
    else if (m_step == 1 && client() && !client()->hasSession()) {
        // Back to Connect: the site just added goes again.
        m_sites->removeSite(std::exchange(m_siteId, {}));
        setStep(0);
    }
}

void FirstRunViewModel::skip() {
    if (m_step == 2) {
        setStep(3);
        return;
    }
    finish();
}

bool FirstRunViewModel::needsSetupToken() const { return client() && client()->setupTokenNeeded(); }

QString FirstRunViewModel::setupTokenText() const { return BackendClient::setupTokenText(); }

void FirstRunViewModel::signIn(const QString& username, const QString& password,
                               const QString& setupToken) {
    BackendClient* c = client();
    if (!c)
        return;
    if (username.trimmed().isEmpty() || password.isEmpty()) {
        m_error = tr("Enter a username and a password.");
        emit changed();
        return;
    }
    m_busy = true;
    m_error.clear();
    emit changed();
    // On a new server this creates the admin account first.
    c->signIn(username.trimmed(), password, setupToken);
}

void FirstRunViewModel::buildLayout() {
    auto* layout = QmlInstance<TileLayoutModel>::find();
    const CameraModel* cams = QmlInstance<CameraModel>::find();
    if (!layout || !cams || cams->rowCount() == 0 || layout->rowCount() > 0)
        return;
    const int n = cams->rowCount();
    layout->applyTemplate(n <= 1 ? QStringLiteral("1") : n <= 4 ? QStringLiteral("2x2")
                          : n <= 9 ? QStringLiteral("3x3") : QStringLiteral("4x4"));
    for (int i = 0; i < n && i < layout->rowCount(); ++i)
        layout->assignCamera(layout->tileIdAt(i), cams->index(i).data(CameraModel::CameraIdRole).toString());
    layout->save();
}

void FirstRunViewModel::finish() {
    m_running = false;
    emit changed();
    if (auto* shell = QmlInstance<ShellViewModel>::find())
        shell->setCurrentArea(QStringLiteral("live"));
}
