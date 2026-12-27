// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QTimer>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

// The toast stack, bottom right above the status bar: at most three, the
// newest at the bottom, each gone after six seconds unless the pointer is
// on the stack. View models send their messages here.
//  - info: a message, sometimes with one action (Undo);
//  - alert: an event, with Play and Dismiss and a red edge;
//  - error: a message from the server.
class ToastHub : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Toasts)
    QML_SINGLETON
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // The pointer is on the stack: no toast leaves meanwhile.
    Q_PROPERTY(bool held READ held WRITE setHeld NOTIFY heldChanged)

  public:
    enum Roles { ToastIdRole = Qt::UserRole + 1, KindRole, TitleRole, DetailRole, ActionTextRole };
    static constexpr int kMax = 3;
    static constexpr int kLifeMs = 6000;

    static ToastHub* create(QQmlEngine*, QJSEngine*) { return QmlInstance<ToastHub>::get(); }
    // No default: QML would then make its own instance instead of create().
    explicit ToastHub(QObject* parent);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool held() const { return m_held; }
    void setHeld(bool held);

    Q_INVOKABLE void show(const QString& message);
    Q_INVOKABLE void showError(const QString& message);
    // An event: Play emits playRequested with the payload.
    Q_INVOKABLE void showAlert(const QString& title, const QString& detail, const QVariant& payload,
                               const QString& actionText = {});
    // A message with one action that emits actionTriggered with data, such
    // as Undo after a delete, kept for lifeMs.
    Q_INVOKABLE void showWithAction(const QString& message, const QString& actionText,
                                    const QVariant& data, int lifeMs = kLifeMs);
    Q_INVOKABLE void activate(int toastId);
    Q_INVOKABLE void dismiss(int toastId);

  signals:
    void countChanged();
    void heldChanged();
    void actionTriggered(const QVariant& data);
    void playRequested(const QVariant& payload);
    // Each message as it is shown.
    void toast(const QString& message);

  private:
    struct Toast {
        int id = 0;
        QString kind;
        QString title;
        QString detail;
        QString actionText;
        QVariant payload;
        qint64 dueMs = 0;
    };
    void push(Toast toast, int lifeMs);
    int rowOf(int toastId) const;
    void expire();

    QList<Toast> m_toasts;
    QTimer m_tick;
    QElapsedTimer m_clock;
    int m_nextId = 1;
    bool m_held = false;
};
