// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class CommandRegistry;
class TileLayoutModel;
class ToastHub;

// The Profiles list of the Live side panel, in sections: the active site's
// personal profiles, those shared with the site, then layouts across sites.
// The first nine carry the 1 to 9 keys that load them.
class ProfileListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

  public:
    enum Role { ProfileIdRole = Qt::UserRole + 1, NameRole, SectionRole, ShortcutRole,
                ActiveRole, DirtyRole, MixedRole, SharedRole };
    struct Row {
        QString id;
        QString name;
        QString section;
        QString shortcut;
        bool active = false;
        bool dirty = false;
        bool mixed = false;
        bool shared = false;
        bool operator==(const Row& o) const {
            return id == o.id && name == o.name && section == o.section &&
                   shortcut == o.shortcut && active == o.active && dirty == o.dirty &&
                   mixed == o.mixed && shared == o.shared;
        }
    };

    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setRows(const QList<Row>& rows);
    const QList<Row>& rows() const { return m_rows; }

  signals:
    void countChanged();

  private:
    QList<Row> m_rows;
};

// The Live toolbar and Profiles list: grid templates, edit mode, Save /
// Save as / Revert with the unsaved dot, and what a profile's menu does.
// It answers the layout.* and profile.load1..9 commands.
class LiveLayoutViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LiveLayout)
    QML_SINGLETON

    // [{id, label, current}] for the Grid template menu, "custom" last.
    Q_PROPERTY(QVariantList templates READ templates NOTIFY layoutChanged)
    // What the template button shows: "4×4", "1+5" or "Custom".
    Q_PROPERTY(QString templateText READ templateText NOTIFY layoutChanged)
    // Tiles move and resize only in edit mode (E).
    Q_PROPERTY(bool editMode READ editMode WRITE setEditMode NOTIFY editModeChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY layoutChanged)
    Q_PROPERTY(bool hasProfile READ hasProfile NOTIFY layoutChanged)
    Q_PROPERTY(QString profileName READ profileName NOTIFY layoutChanged)
    Q_PROPERTY(ProfileListModel* profiles READ profiles CONSTANT)

  public:
    static LiveLayoutViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<LiveLayoutViewModel>::get();
    }
    LiveLayoutViewModel(TileLayoutModel* layout, CommandRegistry* commands, ToastHub* toasts,
                        QObject* parent = nullptr);

    QVariantList templates() const;
    QString templateText() const;
    bool editMode() const { return m_editMode; }
    void setEditMode(bool on);
    bool dirty() const;
    bool hasProfile() const;
    QString profileName() const;
    ProfileListModel* profiles() const { return m_profiles; }

    Q_INVOKABLE void applyTemplate(const QString& id);
    Q_INVOKABLE void save();
    Q_INVOKABLE void revert();
    Q_INVOKABLE bool saveAs(const QString& name);
    Q_INVOKABLE bool createProfile(const QString& name);
    Q_INVOKABLE void load(const QString& profileId);
    Q_INVOKABLE void rename(const QString& profileId, const QString& name);
    Q_INVOKABLE void duplicate(const QString& profileId);
    Q_INVOKABLE void makePersonal(const QString& profileId);
    Q_INVOKABLE void remove(const QString& profileId);
    Q_INVOKABLE QString nameOf(const QString& profileId) const;

  signals:
    void layoutChanged();
    void editModeChanged();
    // G and Ctrl+Shift+S: the toolbar opens the template menu or the name dialog.
    void templateMenuRequested();
    void saveAsRequested();

  private:
    void onCommand(const QString& id);
    void rebuildProfiles();
    void syncCommands();

    QPointer<TileLayoutModel> m_layout;
    QPointer<CommandRegistry> m_commands;
    QPointer<ToastHub> m_toasts;
    ProfileListModel* m_profiles;
    bool m_editMode = false;
};
