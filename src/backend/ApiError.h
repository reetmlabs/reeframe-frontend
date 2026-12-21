// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QString>

class QRestReply;

// What a failed backend request said, read from its JSON body. Two codes
// have a fixed meaning: "pro_required" (a Pro feature on a Community
// server: show message as it is) and "forbidden" (the role lacks
// permission).
struct ApiError {
    int status = 0;
    QString code;
    QString message;
    QString feature;
    QString permission;
    QString learnMoreUrl;

    bool isProRequired() const { return code == QLatin1String("pro_required"); }
    bool isForbidden() const { return code == QLatin1String("forbidden"); }

    static ApiError fromReply(QRestReply& reply);
    static ApiError fromJson(int status, const QByteArray& body);
    // Where Learn more goes when the server sends no link.
    static QString productPageUrl();
    // A sentence for the user: the server's message, or one made from the
    // permission or status when it sent none.
    QString text() const;
};
