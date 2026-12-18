# SPDX-FileCopyrightText: 2026 Reeframe contributors
# SPDX-License-Identifier: Apache-2.0

"""Drives the running app through its accessibility tree, like a user would.

Elements are found by role and accessible name, clicked with the real mouse
pointer at their on-screen position, and typed into with real key events, so
a test passes only if a user could do the same thing.
"""

import time

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi  # noqa: E402

DEFAULT_TIMEOUT = 10.0


class ElementNotFound(AssertionError):
    pass


class Element:
    def __init__(self, accessible):
        self.acc = accessible

    @property
    def role(self):
        return self.acc.get_role_name()

    @property
    def name(self):
        return self.acc.get_name() or ""

    @property
    def description(self):
        return self.acc.get_description() or ""

    def states(self):
        return self.acc.get_state_set()

    def has_state(self, state):
        return self.states().contains(state)

    @property
    def showing(self):
        return self.has_state(Atspi.StateType.SHOWING)

    @property
    def enabled(self):
        return self.has_state(Atspi.StateType.ENABLED)

    @property
    def checked(self):
        return self.has_state(Atspi.StateType.CHECKED)

    @property
    def focused(self):
        return self.has_state(Atspi.StateType.FOCUSED)

    @property
    def text(self):
        """The element's text content, or its name when it has none."""
        iface = self.acc.get_text_iface()
        if iface is not None:
            return Atspi.Text.get_text(iface, 0, Atspi.Text.get_character_count(iface))
        return self.name

    @property
    def value(self):
        iface = self.acc.get_value_iface()
        return None if iface is None else Atspi.Value.get_current_value(iface)

    def extents(self):
        return self.acc.get_extents(Atspi.CoordType.SCREEN)

    def center(self):
        rect = self.extents()
        return rect.x + rect.width // 2, rect.y + rect.height // 2

    def children(self):
        out = []
        for i in range(self.acc.get_child_count()):
            child = self.acc.get_child_at_index(i)
            if child is not None:
                out.append(Element(child))
        return out

    def click(self, button=1, double=False):
        x, y = self.center()
        kind = f"b{button}{'d' if double else 'c'}"
        Atspi.generate_mouse_event(x, y, kind)
        time.sleep(0.15)
        return self

    def double_click(self):
        return self.click(double=True)

    def drag_to(self, target, steps=12):
        """Presses on this element, moves to target in steps, and releases."""
        x0, y0 = self.center()
        x1, y1 = target.center() if isinstance(target, Element) else target
        Atspi.generate_mouse_event(x0, y0, "abs")
        Atspi.generate_mouse_event(x0, y0, "b1p")
        time.sleep(0.1)
        for i in range(1, steps + 1):
            Atspi.generate_mouse_event(x0 + (x1 - x0) * i // steps, y0 + (y1 - y0) * i // steps, "abs")
            time.sleep(0.03)
        time.sleep(0.1)
        Atspi.generate_mouse_event(x1, y1, "b1r")
        time.sleep(0.2)
        return self

    def hover(self):
        x, y = self.center()
        Atspi.generate_mouse_event(x, y, "abs")
        time.sleep(0.15)
        return self

    def type(self, text, clear=True):
        """Clicks into the field and types text with key events."""
        self.click()
        if clear:
            press_keys("ctrl+a")
            press_key("BackSpace")
        Atspi.generate_keyboard_event(0, text, Atspi.KeySynthType.STRING)
        time.sleep(0.1)
        return self

    def __repr__(self):
        return f"<{self.role} {self.name!r}>"


# X keysyms for the keys tests press by name.
_KEYSYMS = {
    "Return": 0xFF0D,
    "Escape": 0xFF1B,
    "Tab": 0xFF09,
    "BackSpace": 0xFF08,
    "Delete": 0xFFFF,
    "Down": 0xFF54,
    "Up": 0xFF52,
    "Left": 0xFF51,
    "Right": 0xFF53,
}


def _keysym(key):
    if key in _KEYSYMS:
        return _KEYSYMS[key]
    if len(key) == 1:
        return ord(key)
    raise ValueError(f"unknown key {key!r}")


def press_key(key):
    Atspi.generate_keyboard_event(_keysym(key), None, Atspi.KeySynthType.SYM)
    time.sleep(0.1)


# X modifier masks, held with LOCKMODIFIERS while the last key is pressed.
_MODIFIER_MASKS = {"shift": 1 << 0, "ctrl": 1 << 2, "alt": 1 << 3}


def press_keys(combo):
    """Presses a chord such as "ctrl+a"."""
    *modifiers, key = combo.split("+")
    mask = 0
    for modifier in modifiers:
        mask |= _MODIFIER_MASKS[modifier]
    if mask:
        Atspi.generate_keyboard_event(mask, None, Atspi.KeySynthType.LOCKMODIFIERS)
    try:
        Atspi.generate_keyboard_event(_keysym(key), None, Atspi.KeySynthType.SYM)
    finally:
        if mask:
            Atspi.generate_keyboard_event(mask, None, Atspi.KeySynthType.UNLOCKMODIFIERS)
    time.sleep(0.1)


def _role(role):
    """The AT-SPI role for a name such as "push button" or "list item".

    Roles are compared by value, since their display names differ between
    at-spi2-core versions ("push button" became "button").
    """
    return getattr(Atspi.Role, role.upper().replace(" ", "_"))


def _matches(element, role, name, contains):
    if role is not None and element.acc.get_role() != _role(role):
        return False
    if name is None:
        return True
    actual = element.name
    return name in actual if contains else actual == name


def walk(root, showing_only=True):
    """Yields every element under root, skipping hidden subtrees."""
    stack = [root]
    while stack:
        element = stack.pop()
        yield element
        try:
            children = element.children()
        except gi.repository.GLib.Error:
            continue
        for child in reversed(children):
            if showing_only and not child.showing:
                continue
            stack.append(child)


class App:
    """The app under test, found on the accessibility bus by process id."""

    def __init__(self, pid, timeout=30.0):
        self.pid = pid
        deadline = time.monotonic() + timeout
        while True:
            root = self._find_root()
            if root is not None:
                # Read every property live, since cached names can lag
                # behind the app's bindings.
                root.acc.set_cache_mask(Atspi.Cache.NONE)
                self.root = root
                return
            if time.monotonic() > deadline:
                raise ElementNotFound(f"app with pid {pid} never appeared on the AT-SPI bus")
            time.sleep(0.25)

    def _find_root(self):
        desktop = Atspi.get_desktop(0)
        for i in range(desktop.get_child_count()):
            app = desktop.get_child_at_index(i)
            if app is not None and app.get_process_id() == self.pid:
                return Element(app)
        return None

    def all(self, role=None, name=None, contains=False, within=None):
        start = within if within is not None else self.root
        return [e for e in walk(start) if e is not start and _matches(e, role, name, contains)]

    def find(self, role=None, name=None, contains=False, within=None, timeout=DEFAULT_TIMEOUT):
        """Waits for the first showing element with this role and name."""
        deadline = time.monotonic() + timeout
        while True:
            found = self.all(role, name, contains, within)
            if found:
                return found[0]
            if time.monotonic() > deadline:
                raise ElementNotFound(
                    f"no showing {role or 'element'} named {name!r} after {timeout}s\n"
                    + self.dump(max_lines=200)
                )
            time.sleep(0.2)

    def exists(self, role=None, name=None, contains=False, within=None):
        return bool(self.all(role, name, contains, within))

    def wait_gone(self, role=None, name=None, contains=False, timeout=DEFAULT_TIMEOUT):
        deadline = time.monotonic() + timeout
        while self.exists(role, name, contains):
            if time.monotonic() > deadline:
                raise AssertionError(f"{role} {name!r} still showing after {timeout}s")
            time.sleep(0.2)

    def wait_until(self, predicate, timeout=DEFAULT_TIMEOUT, message="condition"):
        deadline = time.monotonic() + timeout
        while True:
            result = predicate()
            if result:
                return result
            if time.monotonic() > deadline:
                raise AssertionError(f"{message} not met after {timeout}s\n" + self.dump(max_lines=200))
            time.sleep(0.2)

    def button(self, name, **kwargs):
        return self.find("push button", name, **kwargs)

    def field(self, name, **kwargs):
        """A text field by accessible name, plain or password."""
        deadline = time.monotonic() + kwargs.pop("timeout", DEFAULT_TIMEOUT)
        while True:
            for role in ("text", "password text", "entry"):
                found = self.all(role, name, **kwargs)
                if found:
                    return found[0]
            if time.monotonic() > deadline:
                raise ElementNotFound(f"no field named {name!r}\n" + self.dump(max_lines=200))
            time.sleep(0.2)

    def password_field(self, within=None, timeout=DEFAULT_TIMEOUT):
        """The showing password field. Qt doesn't expose names for these."""
        return self.find("password text", within=within, timeout=timeout)

    def texts(self, within=None):
        """Every showing label's text, for assertions on what is on screen."""
        return [e.name for e in self.all("label", within=within) if e.name]

    def dump(self, max_lines=None, showing_only=True):
        lines = []

        def visit(element, depth):
            if max_lines is not None and len(lines) >= max_lines:
                return
            extra = ""
            if element.role in ("text", "password text"):
                extra = f" text={element.text!r}"
            lines.append(f"{'  ' * depth}[{element.role}] {element.name!r}{extra}")
            for child in element.children():
                if showing_only and not child.showing:
                    continue
                visit(child, depth + 1)

        visit(self.root, 0)
        return "\n".join(lines)
