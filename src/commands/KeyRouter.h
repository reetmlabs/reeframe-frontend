// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <functional>

class CommandRegistry;
class QKeyEvent;

// Turns key presses into commands for the whole app, in one place instead of
// Shortcut items spread over the screens. Also opens global search on two
// quick presses of Shift.
//
// While a text field has focus, keys it needs for typing and editing (single
// letters, arrows, Ctrl+A, Ctrl+Z ...) stay with the field.
class KeyRouter : public QObject {
    Q_OBJECT

  public:
    explicit KeyRouter(CommandRegistry* registry, QObject* parent = nullptr);

    // Two Shift taps closer than this open global search.
    static constexpr int kDoubleShiftMs = 300;

    // For tests: what counts as the focused object. Defaults to
    // QGuiApplication::focusObject().
    void setFocusObjectSource(std::function<QObject*()> source) { m_focusSource = std::move(source); }

    static bool isTextInput(const QObject* object);
    // True if a text field must keep this key.
    static bool textFieldKeepsKey(const QKeyEvent* event);
    // True if a focused control (button, list, switch ...) must keep this
    // key: Space, Enter and the arrows activate and move within controls.
    // An item that wants these keys as commands, such as the camera matrix,
    // sets the property "commandKeys" to true.
    static bool controlKeepsKey(const QObject* focus, const QKeyEvent* event);

    // Handles one key event. Returns true if it ran a command.
    bool handleKey(QKeyEvent* event);

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    CommandRegistry* m_registry;
    std::function<QObject*()> m_focusSource;
    QElapsedTimer m_lastShiftTap;
    bool m_shiftDown = false;
    bool m_otherKeyWhileShift = false;
};
