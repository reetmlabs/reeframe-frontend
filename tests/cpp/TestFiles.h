// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QTemporaryDir>

// Writes files into a temporary directory that lives as long as the test
// run, so QML tests can hand file paths to code that reads from disk.
class TestFiles : public QObject {
    Q_OBJECT
  public:
    using QObject::QObject;

    // Writes content to name inside the temporary directory and returns the
    // absolute path.
    Q_INVOKABLE QString write(const QString& name, const QString& content);

    // Absolute path of name inside the temporary directory, which need not exist.
    Q_INVOKABLE QString path(const QString& name) const;

  private:
    QTemporaryDir m_dir;
};
