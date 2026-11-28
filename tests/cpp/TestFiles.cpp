// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TestFiles.h"
#include <QFile>

QString TestFiles::write(const QString& name, const QString& content) {
    const QString filePath = path(name);
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return {};
    file.write(content.toUtf8());
    return filePath;
}

QString TestFiles::path(const QString& name) const {
    return m_dir.filePath(name);
}
