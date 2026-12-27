// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QAbstractListModel>
#include <QJsonArray>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CommandRegistry;
class ShellViewModel;
class SiteManager;
struct ApiError;

// Rows of maps with fixed role names, for the users table and the role
// permission matrix.
class MapRows : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
  public:
    explicit MapRows(const QList<QByteArray>& roles, QObject* parent = nullptr);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setRows(const QList<QVariantMap>& rows);
    const QList<QVariantMap>& rows() const { return m_rows; }

  private:
    QList<QByteArray> m_roles;
    QList<QVariantMap> m_rows;
};

// Users and roles of the active site: the users table with an inspector to
// change a user's role, enable them or set a new password; the built-in
// roles and their permissions; Add user and Add role. Sign-in (OIDC) and
// the directory pages say what the server offers.
class UsersViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Users)
    QML_SINGLETON
    Q_PROPERTY(QString section READ section NOTIFY sectionChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY listsChanged)
    Q_PROPERTY(QString scopeText READ scopeText NOTIFY listsChanged)
    // {title, message} of the Sign-in and directory pages.
    Q_PROPERTY(QVariantMap pageText READ pageText NOTIFY sectionChanged)
    Q_PROPERTY(MapRows* users READ users CONSTANT)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY listsChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY listsChanged)
    Q_PROPERTY(QVariantList roleOptions READ roleOptions NOTIFY listsChanged)
    Q_PROPERTY(MapRows* matrix READ matrix CONSTANT)
    Q_PROPERTY(QVariantList matrixColumns READ matrixColumns NOTIFY listsChanged)
    Q_PROPERTY(bool canManage READ canManage NOTIFY listsChanged)
    Q_PROPERTY(QString manageReason READ manageReason NOTIFY listsChanged)
    Q_PROPERTY(QString addText READ addText NOTIFY sectionChanged)

    // The selected user, and the inspector's edits.
    Q_PROPERTY(QString currentId READ currentId NOTIFY currentChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY currentChanged)
    Q_PROPERTY(QString currentDetail READ currentDetail NOTIFY currentChanged)
    Q_PROPERTY(bool currentIsMe READ currentIsMe NOTIFY currentChanged)
    Q_PROPERTY(QString editRole READ editRole WRITE setEditRole NOTIFY currentChanged)
    Q_PROPERTY(bool editEnabled READ editEnabled WRITE setEditEnabled NOTIFY currentChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY currentChanged)
    Q_PROPERTY(QString roleDescription READ roleDescription NOTIFY currentChanged)
    // The selected role on the Roles page.
    Q_PROPERTY(QString currentRoleId READ currentRoleId NOTIFY currentChanged)
    Q_PROPERTY(QString currentRoleName READ currentRoleName NOTIFY currentChanged)
    Q_PROPERTY(QString currentRoleText READ currentRoleText NOTIFY currentChanged)
    Q_PROPERTY(QStringList currentRolePermissions READ currentRolePermissions NOTIFY currentChanged)

    // Dialogs: "add", "password", "delete" or "".
    Q_PROPERTY(QString dialog READ dialog WRITE setDialog NOTIFY dialogChanged)
    Q_PROPERTY(QString dialogError READ dialogError NOTIFY dialogChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY dialogChanged)
    Q_PROPERTY(QString deleteQuestion READ deleteQuestion NOTIFY dialogChanged)

    // A refused action, shown where it was clicked; noticePro: pro_required.
    Q_PROPERTY(QString noticeText READ noticeText NOTIFY noticeChanged)
    Q_PROPERTY(bool noticePro READ noticePro NOTIFY noticeChanged)
    Q_PROPERTY(bool canLearnMore READ canLearnMore NOTIFY noticeChanged)

  public:
    static UsersViewModel* create(QQmlEngine*, QJSEngine*) { return QmlInstance<UsersViewModel>::get(); }

    UsersViewModel(SiteManager* sites, ShellViewModel* shell, CommandRegistry* commands,
                   QObject* parent = nullptr);

    QString section() const;
    QVariantList sections() const;
    QString scopeText() const;
    QVariantMap pageText() const;
    MapRows* users() { return &m_userRows; }
    QString query() const { return m_query; }
    void setQuery(const QString& query);
    QString emptyText() const;
    QVariantList roleOptions() const;
    MapRows* matrix() { return &m_matrix; }
    QVariantList matrixColumns() const;
    bool canManage() const;
    QString manageReason() const;
    QString addText() const;

    QString currentId() const { return m_currentId; }
    QString currentName() const;
    QString currentDetail() const;
    bool currentIsMe() const;
    QString editRole() const { return m_editRole; }
    void setEditRole(const QString& role);
    bool editEnabled() const { return m_editEnabled; }
    void setEditEnabled(bool enabled);
    bool dirty() const;
    QString roleDescription() const;
    QString currentRoleId() const { return m_currentRoleId; }
    QString currentRoleName() const;
    QString currentRoleText() const;
    QStringList currentRolePermissions() const;

    QString dialog() const { return m_dialog; }
    void setDialog(const QString& dialog);
    QString dialogError() const { return m_dialogError; }
    bool busy() const { return m_busy; }
    QString deleteQuestion() const;

    QString noticeText() const { return m_noticeText; }
    bool noticePro() const { return m_noticePro; }
    bool canLearnMore() const { return !m_learnMoreUrl.isEmpty(); }

    Q_INVOKABLE void reload();
    // Rows of the users table, or of the matrix's columns (roles).
    Q_INVOKABLE void selectUser(int row);
    Q_INVOKABLE void selectRole(const QString& roleId);
    Q_INVOKABLE void add();
    Q_INVOKABLE void save();
    Q_INVOKABLE void revert();
    Q_INVOKABLE void createUser(const QString& username, const QString& password,
                                const QString& again, const QString& role);
    Q_INVOKABLE void setPassword(const QString& password, const QString& again);
    Q_INVOKABLE void confirmDelete();
    Q_INVOKABLE void learnMore();
    Q_INVOKABLE void dismissNotice();
    // A permission id as people read it: "recordings.export" is Export footage.
    Q_INVOKABLE static QString permissionText(const QString& permission);

  signals:
    void sectionChanged();
    void listsChanged();
    void currentChanged();
    void dialogChanged();
    void noticeChanged();
    void toast(const QString& message);
    void filterFocusRequested();

  private:
    BackendClient* client() const;
    bool active() const;
    void onCommand(const QString& id);
    void updateCommands();
    void rebuildUsers();
    void rebuildMatrix();
    void loadCurrent();
    QJsonObject userById(const QString& id) const;
    QJsonObject roleById(const QString& id) const;
    void showNotice(const ApiError& error);
    void finishDialog(bool ok, const QString& error, const QString& toast);

    QPointer<SiteManager> m_sites;
    QPointer<ShellViewModel> m_shell;
    QPointer<CommandRegistry> m_commands;
    MapRows m_userRows;
    MapRows m_matrix;
    QJsonArray m_users;
    QJsonArray m_roles;
    QString m_me;
    QString m_query;
    QString m_error;
    bool m_loaded = false;
    QString m_currentId;
    QString m_editRole;
    bool m_editEnabled = true;
    QString m_currentRoleId;
    QString m_dialog;
    QString m_dialogError;
    bool m_busy = false;
    QString m_noticeText;
    bool m_noticePro = false;
    QString m_learnMoreUrl;
};
