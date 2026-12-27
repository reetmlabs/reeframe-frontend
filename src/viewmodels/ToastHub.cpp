// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "ToastHub.h"

ToastHub::ToastHub(QObject* parent) : QAbstractListModel(parent) {
    m_clock.start();
    m_tick.setInterval(250);
    connect(&m_tick, &QTimer::timeout, this, &ToastHub::expire);
}

int ToastHub::rowCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : int(m_toasts.size()); }

QVariant ToastHub::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_toasts.size())
        return {};
    const Toast& t = m_toasts.at(index.row());
    switch (role) {
    case ToastIdRole:
        return t.id;
    case KindRole:
        return t.kind;
    case TitleRole:
        return t.title;
    case DetailRole:
        return t.detail;
    case ActionTextRole:
        return t.actionText;
    default:
        return {};
    }
}

QHash<int, QByteArray> ToastHub::roleNames() const {
    return {{ToastIdRole, "toastId"}, {KindRole, "kind"}, {TitleRole, "title"},
            {DetailRole, "detail"}, {ActionTextRole, "actionText"}};
}

void ToastHub::setHeld(bool held) {
    if (m_held == held)
        return;
    m_held = held;
    // Time on the stack doesn't count while held: everything left gets
    // a little time again once the pointer leaves.
    if (!held) {
        const qint64 now = m_clock.elapsed();
        for (Toast& t : m_toasts)
            t.dueMs = qMax(t.dueMs, now + 2000);
    }
    emit heldChanged();
}

void ToastHub::push(Toast toast, int lifeMs) {
    emit this->toast(toast.title);
    toast.id = m_nextId++;
    toast.dueMs = m_clock.elapsed() + qMax(1000, lifeMs);
    // The same message again only restarts its time.
    for (Toast& t : m_toasts) {
        if (t.kind == toast.kind && t.title == toast.title && t.detail == toast.detail &&
            t.actionText.isEmpty() && toast.actionText.isEmpty()) {
            t.dueMs = toast.dueMs;
            return;
        }
    }
    if (m_toasts.size() >= kMax) {
        beginRemoveRows({}, 0, 0);
        m_toasts.removeFirst();
        endRemoveRows();
    }
    beginInsertRows({}, int(m_toasts.size()), int(m_toasts.size()));
    m_toasts.append(toast);
    endInsertRows();
    emit countChanged();
    m_tick.start();
}

void ToastHub::show(const QString& message) {
    if (!message.isEmpty())
        push({0, QStringLiteral("info"), message, {}, {}, {}, 0}, kLifeMs);
}

void ToastHub::showError(const QString& message) {
    if (!message.isEmpty())
        push({0, QStringLiteral("error"), message, {}, {}, {}, 0}, kLifeMs);
}

void ToastHub::showAlert(const QString& title, const QString& detail, const QVariant& payload,
                         const QString& actionText) {
    push({0, QStringLiteral("alert"), title, detail, actionText.isEmpty() ? tr("Play") : actionText, payload, 0},
         kLifeMs);
}

void ToastHub::showWithAction(const QString& message, const QString& actionText, const QVariant& data,
                              int lifeMs) {
    if (!message.isEmpty())
        push({0, QStringLiteral("info"), message, {}, actionText, data, 0}, lifeMs);
}

int ToastHub::rowOf(int toastId) const {
    for (int i = 0; i < m_toasts.size(); ++i)
        if (m_toasts.at(i).id == toastId)
            return i;
    return -1;
}

void ToastHub::activate(int toastId) {
    const int row = rowOf(toastId);
    if (row < 0)
        return;
    const Toast t = m_toasts.at(row);
    dismiss(toastId);
    if (t.kind == QLatin1String("alert"))
        emit playRequested(t.payload);
    else
        emit actionTriggered(t.payload);
}

void ToastHub::dismiss(int toastId) {
    const int row = rowOf(toastId);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_toasts.removeAt(row);
    endRemoveRows();
    emit countChanged();
    if (m_toasts.isEmpty())
        m_tick.stop();
}

void ToastHub::expire() {
    if (m_held)
        return;
    const qint64 now = m_clock.elapsed();
    for (int i = int(m_toasts.size()) - 1; i >= 0; --i)
        if (m_toasts.at(i).dueMs <= now)
            dismiss(m_toasts.at(i).id);
}
