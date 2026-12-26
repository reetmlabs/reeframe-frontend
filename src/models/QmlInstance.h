// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QJSEngine>

class QQmlEngine;

// The one instance of T that main() or the test setup created, which a QML
// singleton type's create() hands to the engine.
template <typename T> class QmlInstance {
  public:
    static void set(T* instance) {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        s_instance = instance;
    }
    static T* get() {
        Q_ASSERT_X(s_instance, "QmlInstance", "set the instance before QML uses it");
        return s_instance;
    }
    // The instance, or null where none was set (unit tests of one class).
    static T* find() { return s_instance; }

  private:
    static inline T* s_instance = nullptr;
};
