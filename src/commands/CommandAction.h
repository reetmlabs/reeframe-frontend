// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class CommandRegistry;

// One command as live properties, for a button or menu item to bind to:
//   CommandAction { id: snap; commandId: "tile.snapshot" }
//   ToolbarButton { action: snap }
class CommandAction : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString commandId READ commandId WRITE setCommandId NOTIFY commandIdChanged)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QString iconSource READ iconSource NOTIFY changed)
    Q_PROPERTY(QString shortcut READ shortcut NOTIFY changed)
    Q_PROPERTY(QString toolTip READ toolTip NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(QString disabledReason READ disabledReason NOTIFY changed)
    Q_PROPERTY(bool checkable READ checkable NOTIFY changed)
    Q_PROPERTY(bool checked READ checked NOTIFY changed)

  public:
    explicit CommandAction(QObject* parent = nullptr);
    // Tests and C++ callers pass the registry; QML uses the app's one.
    CommandAction(CommandRegistry* registry, const QString& commandId, QObject* parent = nullptr);

    QString commandId() const { return m_id; }
    void setCommandId(const QString& id);

    QString text() const;
    QString icon() const;
    QString iconSource() const;
    QString shortcut() const;
    QString toolTip() const;
    bool enabled() const;
    bool available() const;
    QString disabledReason() const;
    bool checkable() const;
    bool checked() const;

    Q_INVOKABLE bool trigger();

  signals:
    void commandIdChanged();
    void changed();
    // The command ran, from its key, a menu, the palette or trigger().
    void triggered();

  private:
    CommandRegistry* registry() const;
    void connectRegistry();

    QPointer<CommandRegistry> m_registry;
    QString m_id;
};
