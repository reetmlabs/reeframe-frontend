// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class BackendClient;
class CameraModel;
class CommandRegistry;
class SiteManager;

// The cameras of the active site as the Cameras table shows them: one row
// per camera with its status and settings in words, narrowed by the side
// panel's status and the filter field.
class CameraRows : public QSortFilterProxyModel {
    Q_OBJECT
    QML_ANONYMOUS

  public:
    enum Roles {
        StatusTextRole = Qt::UserRole + 100,
        StatusToneRole,
        ModelTextRole,
        StreamsTextRole,
        MotionTextRole,
        LiveStreamTextRole,
    };

    explicit CameraRows(QObject* parent = nullptr);

    // recording, problem, idle, disabled or all.
    void setStatus(const QString& status);
    void setQuery(const QString& query);

    // Which status a camera row is in.
    static QString statusOf(const QModelIndex& sourceIndex);
    QString idAt(int row) const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

  protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

  private:
    QString m_status = QStringLiteral("all");
    QString m_query;
};

// Cameras: the setup list of the active site's cameras. Status filters with
// counts, the filter text, the selection and what can be done to it, and
// the delete confirmation. Handles the setup list commands (Add, Filter,
// Delete, Open) while Cameras is the open area.
class CamerasViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Cameras)
    QML_SINGLETON
    Q_PROPERTY(CameraRows* rows READ rows CONSTANT)
    Q_PROPERTY(QString status READ status WRITE setStatus NOTIFY statusChanged)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    // [{sectionId, title, count, tone}] for the side panel.
    Q_PROPERTY(QVariantList sections READ sections NOTIFY sectionsChanged)
    Q_PROPERTY(QStringList selectedIds READ selectedIds NOTIFY selectionChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    // The camera the inspector shows: the one selected, or none.
    Q_PROPERTY(QString currentId READ currentId NOTIFY selectionChanged)
    Q_PROPERTY(bool canWrite READ canWrite NOTIFY permissionsChanged)
    Q_PROPERTY(QString writeReason READ writeReason NOTIFY permissionsChanged)
    Q_PROPERTY(QString emptyText READ emptyText NOTIFY sectionsChanged)
    // "Enable 3 cameras": the selection actions' labels.
    Q_PROPERTY(QString enableText READ enableText NOTIFY selectionChanged)
    Q_PROPERTY(QString disableText READ disableText NOTIFY selectionChanged)
    Q_PROPERTY(QString deleteText READ deleteText NOTIFY selectionChanged)
    Q_PROPERTY(bool deleteDialogOpen READ deleteDialogOpen WRITE setDeleteDialogOpen NOTIFY deleteDialogChanged)
    Q_PROPERTY(QString deleteQuestion READ deleteQuestion NOTIFY deleteDialogChanged)
    Q_PROPERTY(bool addDialogOpen READ addDialogOpen WRITE setAddDialogOpen NOTIFY addDialogChanged)

  public:
    static CamerasViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<CamerasViewModel>::get();
    }

    CamerasViewModel(CameraModel* cameras, SiteManager* sites, CommandRegistry* commands,
                     QObject* parent = nullptr);

    CameraRows* rows() { return &m_rows; }
    QString status() const { return m_status; }
    void setStatus(const QString& status);
    QString query() const { return m_query; }
    void setQuery(const QString& query);
    QVariantList sections() const;
    QStringList selectedIds() const { return m_selected; }
    int selectionCount() const { return int(m_selected.size()); }
    QString currentId() const { return m_selected.size() == 1 ? m_selected.first() : QString(); }
    bool canWrite() const;
    QString writeReason() const;
    QString emptyText() const;
    QString enableText() const;
    QString disableText() const;
    QString deleteText() const;
    bool deleteDialogOpen() const { return m_deleteOpen; }
    void setDeleteDialogOpen(bool open);
    QString deleteQuestion() const;
    bool addDialogOpen() const { return m_addOpen; }
    void setAddDialogOpen(bool open);

    // The table's selection, as rows of `rows`.
    Q_INVOKABLE void selectRows(const QList<int>& rows);
    Q_INVOKABLE void enableSelected(bool enabled);
    Q_INVOKABLE void requestDelete();
    Q_INVOKABLE void confirmDelete();

  signals:
    void statusChanged();
    void queryChanged();
    void sectionsChanged();
    void selectionChanged();
    void permissionsChanged();
    void deleteDialogChanged();
    void addDialogChanged();
    // Ctrl+F: the filter field should take focus.
    void filterFocusRequested();
    // Enter on a row: the inspector should take focus.
    void inspectorFocusRequested();
    void toast(const QString& message);

  private:
    BackendClient* client() const;
    void watchClient();
    void onCommand(const QString& id);
    void updateCommands();
    void dropMissingSelection();

    QPointer<CameraModel> m_cameras;
    QPointer<SiteManager> m_sites;
    QPointer<CommandRegistry> m_commands;
    QPointer<BackendClient> m_client;
    CameraRows m_rows;
    QString m_status = QStringLiteral("all");
    QString m_query;
    QStringList m_selected;
    // Ids the delete dialog asks about, fixed when it opens.
    QStringList m_toDelete;
    bool m_deleteOpen = false;
    bool m_addOpen = false;
};
