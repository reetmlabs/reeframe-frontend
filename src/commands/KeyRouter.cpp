// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "KeyRouter.h"

#include "CommandRegistry.h"

#include <QGuiApplication>
#include <QKeyEvent>

KeyRouter::KeyRouter(CommandRegistry* registry, QObject* parent)
    : QObject(parent), m_registry(registry),
      m_focusSource([] { return QGuiApplication::focusObject(); }) {}

bool KeyRouter::isTextInput(const QObject* object) {
    if (!object)
        return false;
    // Widget fields too, such as the file name in a save dialog.
    for (const char* type : {"QQuickTextInput", "QQuickTextEdit", "QLineEdit", "QTextEdit",
                             "QPlainTextEdit", "QAbstractSpinBox"})
        if (object->inherits(type))
            return true;
    return false;
}

bool KeyRouter::textFieldKeepsKey(const QKeyEvent* event) {
    const Qt::KeyboardModifiers mods =
        event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const int key = event->key();
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return false;
    if (key == Qt::Key_Escape)
        return true;
    // Typing, moving the cursor and deleting.
    if (mods == Qt::NoModifier)
        return true;
    if (mods == Qt::ControlModifier) {
        switch (key) {
        case Qt::Key_A:
        case Qt::Key_C:
        case Qt::Key_V:
        case Qt::Key_X:
        case Qt::Key_Z:
        case Qt::Key_Y:
        case Qt::Key_Left:
        case Qt::Key_Right:
        case Qt::Key_Backspace:
        case Qt::Key_Delete:
        case Qt::Key_Home:
        case Qt::Key_End:
            return true;
        default:
            return false;
        }
    }
    return false;
}

bool KeyRouter::controlKeepsKey(const QObject* focus, const QKeyEvent* event) {
    if (!focus || focus->inherits("QQuickRootItem") || focus->inherits("QWindow"))
        return false;
    if (focus->property("commandKeys").toBool())
        return false;
    // A control that acts on keys of its own lists them, e.g. Delete on a
    // filter chip or F2 in the profile list.
    const QVariantList own = focus->property("ownKeys").toList();
    for (const QVariant& key : own)
        if (key.toInt() == event->key())
            return true;
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;
    switch (event->key()) {
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Home:
    case Qt::Key_End:
    case Qt::Key_PageUp:
    case Qt::Key_PageDown:
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Escape:
        return true;
    default:
        return false;
    }
}

bool KeyRouter::handleKey(QKeyEvent* event) {
    if (event->type() == QEvent::KeyRelease) {
        if (event->key() == Qt::Key_Shift && !event->isAutoRepeat()) {
            const bool tap = m_shiftDown && !m_otherKeyWhileShift;
            m_shiftDown = false;
            if (tap) {
                if (m_lastShiftTap.isValid() && m_lastShiftTap.elapsed() <= kDoubleShiftMs &&
                    !m_registry->keysPaused()) {
                    m_lastShiftTap.invalidate();
                    return m_registry->trigger(QStringLiteral("search.open"));
                }
                m_lastShiftTap.start();
            }
        }
        return false;
    }

    if (event->type() != QEvent::KeyPress)
        return false;

    if (event->key() == Qt::Key_Shift) {
        if (!event->isAutoRepeat()) {
            m_shiftDown = true;
            m_otherKeyWhileShift = false;
        }
        return false;
    }
    if (m_shiftDown)
        m_otherKeyWhileShift = true;
    m_lastShiftTap.invalidate();

    switch (event->key()) {
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
    case Qt::Key_AltGr:
        return false;
    default:
        break;
    }

    QObject* focus = m_focusSource();
    if (isTextInput(focus) ? textFieldKeepsKey(event) : controlKeepsKey(focus, event))
        return false;

    Qt::KeyboardModifiers mods = event->modifiers() & ~Qt::KeypadModifier;
    QString id = m_registry->commandForKey(QKeySequence(QKeyCombination(mods, Qt::Key(event->key()))));
    // Keys such as "+" or "[" need Shift on some layouts.
    if (id.isEmpty() && (mods & Qt::ShiftModifier) && !(event->key() >= Qt::Key_A && event->key() <= Qt::Key_Z))
        id = m_registry->commandForKey(
            QKeySequence(QKeyCombination(mods & ~Qt::ShiftModifier, Qt::Key(event->key()))));
    if (id.isEmpty())
        return false;
    return m_registry->trigger(id);
}

bool KeyRouter::eventFilter(QObject* watched, QEvent* event) {
    // Only the app's own windows: keys typed into a system dialog, such as a
    // file dialog, never run commands.
    if ((event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
        watched->inherits("QQuickWindow"))
        return handleKey(static_cast<QKeyEvent*>(event));
    return QObject::eventFilter(watched, event);
}
