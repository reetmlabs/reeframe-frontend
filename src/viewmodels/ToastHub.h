// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

// Where view models send short messages for the app's toast: the window
// shows each one as it comes.
class ToastHub : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Toasts)
    QML_SINGLETON

  public:
    static ToastHub* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ToastHub>::get(); }
    using QObject::QObject;

    Q_INVOKABLE void show(const QString& message) {
        if (!message.isEmpty())
            emit toast(message);
    }

  signals:
    void toast(const QString& message);
};
