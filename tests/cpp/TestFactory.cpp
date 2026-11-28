// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TestFactory.h"
#include "SiteManager.h"
#include <QJSEngine>

TestFactory::TestFactory(AppDatabase* db, CoordinatorManager* coordinatorManager, QObject* parent)
    : QObject(parent), m_db(db), m_coordinatorManager(coordinatorManager) {}

QObject* TestFactory::newSiteManager() {
    auto* siteManager = new SiteManager(m_db, m_coordinatorManager);
    QJSEngine::setObjectOwnership(siteManager, QJSEngine::JavaScriptOwnership);
    return siteManager;
}
