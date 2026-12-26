// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "FocusOnSignal.h"
#include <QMetaMethod>

void FocusOnSignal::setSource(QObject* source) {
    if (m_source == source)
        return;
    m_source = source;
    reconnect();
    emit changed();
}

void FocusOnSignal::setSignalName(const QString& name) {
    if (m_signal == name)
        return;
    m_signal = name;
    reconnect();
    emit changed();
}

void FocusOnSignal::setTarget(QQuickItem* target) {
    if (m_target == target)
        return;
    m_target = target;
    emit changed();
}

void FocusOnSignal::reconnect() {
    disconnect(m_connection);
    if (!m_source || m_signal.isEmpty())
        return;
    const QMetaObject* meta = m_source->metaObject();
    for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
        const QMetaMethod method = meta->method(i);
        if (method.methodType() == QMetaMethod::Signal && method.name() == m_signal.toLatin1()) {
            m_connection = connect(m_source, method, this,
                                   metaObject()->method(metaObject()->indexOfSlot("fire()")));
            return;
        }
    }
    qWarning("FocusOnSignal: %s has no signal %s", meta->className(), qPrintable(m_signal));
}

void FocusOnSignal::fire() {
    if (m_target && m_target->isVisible())
        m_target->forceActiveFocus(Qt::ShortcutFocusReason);
}
