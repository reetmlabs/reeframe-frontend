// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SecretStore.h"
#include "AppDatabase.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

// Installed for Qt 6 it is qt6keychain/; built from source, qtkeychain/.
#if __has_include(<qt6keychain/keychain.h>)
#include <qt6keychain/keychain.h>
#else
#include <qtkeychain/keychain.h>
#endif

namespace {
const char* const kService = "Reeframe";
const char* const kKey = "sign-in";
} // namespace

// ------------------------------------------------------------ KeychainBackend

void KeychainBackend::read(std::function<void(Result, const QByteArray&)> done) {
    auto* job = new QKeychain::ReadPasswordJob(QString::fromLatin1(kService), this);
    job->setKey(QString::fromLatin1(kKey));
    connect(job, &QKeychain::Job::finished, this, [job, done] {
        if (job->error() == QKeychain::NoError)
            done(Result::Ok, job->binaryData());
        else if (job->error() == QKeychain::EntryNotFound)
            done(Result::Missing, {});
        else
            done(Result::Unavailable, {});
    });
    job->start();
}

void KeychainBackend::write(const QByteArray& data, std::function<void(bool)> done) {
    auto* job = new QKeychain::WritePasswordJob(QString::fromLatin1(kService), this);
    job->setKey(QString::fromLatin1(kKey));
    job->setBinaryData(data);
    connect(job, &QKeychain::Job::finished, this,
            [job, done] { done(job->error() == QKeychain::NoError); });
    job->start();
}

// ---------------------------------------------------------------- SecretStore

SecretStore::SecretStore(AppDatabase* db, QObject* parent)
    : QObject(parent), m_db(db), m_values(db->loadSecrets()) {}

void SecretStore::useKeychain(SecretBackend* backend, int timeoutMs) {
    if (!backend)
        return;
    QEventLoop loop;
    bool answered = false;
    SecretBackend::Result result = SecretBackend::Result::Unavailable;
    QByteArray data;
    backend->read([&](SecretBackend::Result r, const QByteArray& d) {
        if (answered)
            return;
        answered = true;
        result = r;
        data = d;
        loop.quit();
    });
    if (!answered) {
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
    }
    answered = true;
    if (result == SecretBackend::Result::Unavailable)
        return;

    // What the database holds was written while the keychain was out of
    // reach, so it is newer.
    QHash<QString, QString> merged;
    const QJsonObject stored = QJsonDocument::fromJson(data).object();
    for (auto it = stored.begin(); it != stored.end(); ++it)
        merged.insert(it.key(), it.value().toString());
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        merged.insert(it.key(), it.value());
    m_values = merged;
    m_backend = backend;
    persist();
}

void SecretStore::setValue(const QString& key, const QString& value) {
    if (m_values.value(key) == value)
        return;
    if (value.isEmpty())
        m_values.remove(key);
    else
        m_values.insert(key, value);
    if (m_backend) {
        persist();
    } else if (value.isEmpty()) {
        m_db->deleteSecret(key);
    } else {
        m_db->saveSecret(key, value);
    }
}

void SecretStore::setValues(const QHash<QString, QString>& values) {
    QHash<QString, QString> changed;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (m_values.value(it.key()) == it.value())
            continue;
        changed.insert(it.key(), it.value());
        if (it.value().isEmpty())
            m_values.remove(it.key());
        else
            m_values.insert(it.key(), it.value());
    }
    if (changed.isEmpty())
        return;
    if (m_backend)
        persist();
    else
        m_db->saveSecrets(changed);
}

void SecretStore::removePrefix(const QString& prefix) {
    const QStringList keys = m_values.keys();
    for (const QString& key : keys)
        if (key.startsWith(prefix))
            setValue(key, {});
}

QByteArray SecretStore::serialized() const {
    QJsonObject obj;
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        obj.insert(it.key(), it.value());
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
}

void SecretStore::persist() {
    if (!m_backend)
        return;
    // One write at a time; the latest values follow the one in flight.
    if (m_writing) {
        m_writeAgain = true;
        return;
    }
    m_writing = true;
    m_backend->write(serialized(), [this, guard = QPointer<SecretStore>(this)](bool ok) {
        if (!guard)
            return;
        m_writing = false;
        if (!ok) {
            fallBack();
        } else {
            // In the keychain now: the database keeps none.
            m_db->clearSecrets();
            if (m_writeAgain) {
                m_writeAgain = false;
                persist();
            }
        }
        emit written(ok);
    });
}

void SecretStore::fallBack() {
    m_backend = nullptr;
    m_writeAgain = false;
    m_db->clearSecrets();
    for (auto it = m_values.cbegin(); it != m_values.cend(); ++it)
        m_db->saveSecret(it.key(), it.value());
}
