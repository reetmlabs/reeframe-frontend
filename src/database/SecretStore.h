// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>

class AppDatabase;

// Where secrets go when the system keychain takes them: one entry holding
// every secret of the app.
class SecretBackend : public QObject {
    Q_OBJECT
  public:
    enum class Result { Ok, Missing, Unavailable };
    using QObject::QObject;
    virtual void read(std::function<void(Result, const QByteArray&)> done) = 0;
    virtual void write(const QByteArray& data, std::function<void(bool ok)> done) = 0;
};

// The system keychain through QtKeychain.
class KeychainBackend : public SecretBackend {
    Q_OBJECT
  public:
    using SecretBackend::SecretBackend;
    void read(std::function<void(Result, const QByteArray&)> done) override;
    void write(const QByteArray& data, std::function<void(bool ok)> done) override;
};

// Sign-in tokens and other secrets, by key. They live in the system keychain
// once useKeychain() has reached it, otherwise in the app database, which
// only its owner can read. Reaching the keychain moves what the database
// held into it; losing it moves everything back.
class SecretStore : public QObject {
    Q_OBJECT
  public:
    explicit SecretStore(AppDatabase* db, QObject* parent = nullptr);

    // Reads the keychain, waiting at most timeoutMs, then keeps secrets
    // there. Without an answer the database keeps them.
    void useKeychain(SecretBackend* backend, int timeoutMs = 5000);
    bool inKeychain() const { return m_backend != nullptr; }

    QString value(const QString& key) const { return m_values.value(key); }
    // An empty value removes the key.
    void setValue(const QString& key, const QString& value);
    // Sets several keys in one write, so a reader never finds some of them
    // new and some old (an access and a refresh token, say).
    void setValues(const QHash<QString, QString>& values);
    void removePrefix(const QString& prefix);

  signals:
    // A keychain write finished, for tests.
    void written(bool ok);

  private:
    void persist();
    void fallBack();
    QByteArray serialized() const;

    AppDatabase* m_db;
    QPointer<SecretBackend> m_backend;
    QHash<QString, QString> m_values;
    bool m_writing = false;
    bool m_writeAgain = false;
};
