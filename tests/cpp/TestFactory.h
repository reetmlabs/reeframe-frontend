// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>

class AppDatabase;
class CoordinatorManager;
class SiteManager;

// Creates extra instances of app objects for QML tests that must not touch
// the shared ones the models listen to.
class TestFactory : public QObject {
    Q_OBJECT
  public:
    TestFactory(AppDatabase* db, CoordinatorManager* coordinatorManager, QObject* parent = nullptr);

    // A new SiteManager on the shared database, owned by the calling JavaScript.
    Q_INVOKABLE QObject* newSiteManager();

    // A new BackendClient for url, owned by the calling JavaScript.
    Q_INVOKABLE QObject* newBackendClient(const QString& url);

    // RestreamAuth for QML tests: bind(), and loginFor() as "user:password",
    // or "" without a login.
    Q_INVOKABLE void bindRestreamUrl(const QString& restreamUrl, QObject* client);
    Q_INVOKABLE QString restreamLoginFor(const QString& restreamUrl);

  private:
    AppDatabase* m_db;
    CoordinatorManager* m_coordinatorManager;
};
