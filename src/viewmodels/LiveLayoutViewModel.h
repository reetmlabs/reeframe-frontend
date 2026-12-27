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
                ActiveRole, DirtyRole, MixedRole, SharedRole, DescriptionRole };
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
    // The matrix in its own window (Ctrl+Shift+D), for another monitor; the
    // same items move there, so video doesn't restart. Live then says where
    // it went. Docking back, or closing the window, returns it.
    Q_PROPERTY(bool floating READ floating WRITE setFloating NOTIFY floatingChanged)
    Q_PROPERTY(bool floatFullScreen READ floatFullScreen WRITE setFloatFullScreen NOTIFY floatingChanged)
    Q_PROPERTY(QString floatTitle READ floatTitle NOTIFY layoutChanged)
    Q_PROPERTY(ProfileListModel* profiles READ profiles CONSTANT)

    // What is open: the Grid template menu (G), the name dialog for a new
    // profile, a rename or Save as, the delete confirmation and the
    // share-with-site picker. QML binds its popups to these.
    Q_PROPERTY(bool templateMenuOpen READ templateMenuOpen WRITE setTemplateMenuOpen
                   NOTIFY dialogsChanged)
    // The same menu in the floating window's toolbar. "layout.grid" opens
    // the one in the window that has the focus.
    Q_PROPERTY(bool floatTemplateMenuOpen READ floatTemplateMenuOpen WRITE setFloatTemplateMenuOpen
                   NOTIFY dialogsChanged)
    // "", "create", "rename" or "saveAs".
    Q_PROPERTY(QString nameDialog READ nameDialog NOTIFY dialogsChanged)
    Q_PROPERTY(QString nameDialogTitle READ nameDialogTitle NOTIFY dialogsChanged)
    Q_PROPERTY(QString nameDialogAction READ nameDialogAction NOTIFY dialogsChanged)
    Q_PROPERTY(QString nameDialogInitial READ nameDialogInitial NOTIFY dialogsChanged)
    Q_PROPERTY(QString deleteProfileId READ deleteProfileId NOTIFY dialogsChanged)
    Q_PROPERTY(QString deleteMessage READ deleteMessage NOTIFY dialogsChanged)
    Q_PROPERTY(QString shareProfileId READ shareProfileId NOTIFY dialogsChanged)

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
    bool floating() const { return m_floating; }
    void setFloating(bool floating);
    bool floatFullScreen() const { return m_floatFullScreen; }
    void setFloatFullScreen(bool fullScreen);
    QString floatTitle() const;
    ProfileListModel* profiles() const { return m_profiles; }
    bool templateMenuOpen() const { return m_templateMenuOpen; }
    void setTemplateMenuOpen(bool open);
    bool floatTemplateMenuOpen() const { return m_floatTemplateMenuOpen; }
    void setFloatTemplateMenuOpen(bool open);
    QString nameDialog() const { return m_nameDialog; }
    QString nameDialogTitle() const;
    QString nameDialogAction() const;
    QString nameDialogInitial() const;
    QString deleteProfileId() const { return m_deleteId; }
    QString deleteMessage() const;
    QString shareProfileId() const { return m_shareId; }

    Q_INVOKABLE void requestCreate();
    Q_INVOKABLE void requestRename(const QString& profileId);
    Q_INVOKABLE void requestSaveAs();
    // Creates, renames or saves as, by the open dialog; false keeps it open.
    Q_INVOKABLE bool submitName(const QString& name);
    Q_INVOKABLE void closeNameDialog();
    Q_INVOKABLE void requestDelete(const QString& profileId);
    Q_INVOKABLE void confirmDelete();
    Q_INVOKABLE void closeDelete();
    Q_INVOKABLE void requestShare(const QString& profileId);
    Q_INVOKABLE void shareWith(const QString& siteId);
    Q_INVOKABLE void closeShare();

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
    void floatingChanged();
    void layoutChanged();
    void editModeChanged();
    void dialogsChanged();

  private:
    void onCommand(const QString& id);
    void rebuildProfiles();
    void refreshActiveRow();
    void syncCommands();

    QPointer<TileLayoutModel> m_layout;
    QPointer<CommandRegistry> m_commands;
    QPointer<ToastHub> m_toasts;
    ProfileListModel* m_profiles;
    bool m_editMode = false;
    bool m_floating = false;
    bool m_floatFullScreen = false;
    bool m_templateMenuOpen = false;
    bool m_floatTemplateMenuOpen = false;
    QString m_nameDialog;
    QString m_nameProfile;
    QString m_deleteId;
    QString m_shareId;
};
