// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TestFactory.h"
#include "BackendClient.h"
#include "RestreamAuth.h"
#include "SiteManager.h"
#include <QJSEngine>

TestFactory::TestFactory(AppDatabase* db, CoordinatorManager* coordinatorManager, QObject* parent)
    : QObject(parent), m_db(db), m_coordinatorManager(coordinatorManager) {}

QObject* TestFactory::newSiteManager() {
    auto* siteManager = new SiteManager(m_db, m_coordinatorManager);
    QJSEngine::setObjectOwnership(siteManager, QJSEngine::JavaScriptOwnership);
    return siteManager;
}

QObject* TestFactory::newBackendClient(const QString& url) {
    auto* client = new BackendClient(QStringLiteral("test-node"), QUrl(url));
    QJSEngine::setObjectOwnership(client, QJSEngine::JavaScriptOwnership);
    return client;
}

void TestFactory::bindRestreamUrl(const QString& restreamUrl, QObject* client) {
    RestreamAuth::bind(restreamUrl, qobject_cast<BackendClient*>(client));
}

QString TestFactory::restreamLoginFor(const QString& restreamUrl) {
    const RestreamAuth::Login login = RestreamAuth::loginFor(restreamUrl);
    return login.isEmpty() ? QString() : login.username + ":" + login.password;
}
