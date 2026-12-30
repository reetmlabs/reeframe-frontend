// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

// Gives an item keyboard focus whenever a view model emits a signal, e.g.
// the filter field on Ctrl+F:
//   FocusOnSignal { source: Cameras; signal: "filterFocusRequested"; target: filterField }
class FocusOnSignal : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* source READ source WRITE setSource NOTIFY changed)
    Q_PROPERTY(QString signal READ signalName WRITE setSignalName NOTIFY changed)
    Q_PROPERTY(QQuickItem* target READ target WRITE setTarget NOTIFY changed)

  public:
    using QObject::QObject;

    QObject* source() const { return m_source; }
    void setSource(QObject* source);
    QString signalName() const { return m_signal; }
    void setSignalName(const QString& name);
    QQuickItem* target() const { return m_target; }
    void setTarget(QQuickItem* target);

  public slots:
    void fire();

  signals:
    void changed();

  private:
    void reconnect();

    QPointer<QObject> m_source;
    QString m_signal;
    QPointer<QQuickItem> m_target;
    QMetaObject::Connection m_connection;
};
