// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"
#include <QAbstractListModel>
#include <QJsonObject>
#include <QPointer>
#include <QtQml/qqmlregistration.h>

class AppPrefs;
class BackendClient;
class CommandRegistry;
class OverlayPrefs;
class SiteManager;

// The Settings window (Ctrl+,): sections on the left, the chosen section's
// settings as rows on the right, or every row matching "Find a setting".
// Each row has a kind the window draws (switch, choice, combo, slot, text,
// info, action, shortcut); changes apply at once.
class PreferencesModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Preferences)
    QML_SINGLETON
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)
    Q_PROPERTY(QVariantList sections READ sections NOTIFY rowsRebuilt)
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY rowsRebuilt)
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY rowsRebuilt)
    Q_PROPERTY(QString heading READ heading NOTIFY rowsRebuilt)
    Q_PROPERTY(QString subheading READ subheading NOTIFY rowsRebuilt)
    Q_PROPERTY(bool passwordOpen READ passwordOpen WRITE setPasswordOpen NOTIFY passwordChanged)
    Q_PROPERTY(QString passwordError READ passwordError NOTIFY passwordChanged)
    Q_PROPERTY(bool passwordBusy READ passwordBusy NOTIFY passwordChanged)

  public:
    static PreferencesModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<PreferencesModel>::get();
    }

    enum Roles {
        KeyRole = Qt::UserRole + 1,
        KindRole,
        TitleRole,
        DescriptionRole,
        ValueRole,
        OptionsRole,
        EnabledRole,
        SectionTitleRole, // set on the first row of a section in search results
        OptionTextsRole,
        IndexRole, // of the value among the options, or -1
    };

    PreferencesModel(AppPrefs* app, OverlayPrefs* overlay, SiteManager* sites,
                     CommandRegistry* commands, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isOpen() const { return m_open; }
    void setOpen(bool open);
    QVariantList sections() const;
    QString current() const { return m_current; }
    void setCurrent(const QString& id);
    QString query() const { return m_query; }
    void setQuery(const QString& query);
    QString heading() const;
    QString subheading() const;
    bool passwordOpen() const { return m_passwordOpen; }
    void setPasswordOpen(bool open);
    QString passwordError() const { return m_passwordError; }
    bool passwordBusy() const { return m_passwordBusy; }

    Q_INVOKABLE void setValue(const QString& key, const QVariant& value);
    // Chooses a row's option by its index.
    Q_INVOKABLE void choose(int row, int option);
    // An action row's button.
    Q_INVOKABLE void activate(const QString& key);
    Q_INVOKABLE void changePassword(const QString& current, const QString& next,
                                    const QString& again);
    // What Copy diagnostics puts on the clipboard.
    Q_INVOKABLE QString diagnostics() const;

  signals:
    void openChanged();
    void rowsRebuilt();
    void passwordChanged();
    void toast(const QString& message);

  private:
    struct Row {
        QString key, section, kind, title, description;
        QVariantList options;
        QVariant value; // for rows whose value isn't a stored preference
        bool enabled = true;
    };
    QList<Row> allRows() const;
    QVariant valueOf(const Row& row) const;
    void rebuild();
    void fetchLicense();
    BackendClient* client() const;

    QPointer<AppPrefs> m_app;
    QPointer<OverlayPrefs> m_overlay;
    QPointer<SiteManager> m_sites;
    QPointer<CommandRegistry> m_commands;
    QList<Row> m_rows;
    QStringList m_sectionTitlesShown; // per m_rows index: "" or the title
    QString m_current = QStringLiteral("appearance");
    QString m_query;
    bool m_open = false;
    QJsonObject m_license;
    bool m_passwordOpen = false;
    bool m_passwordBusy = false;
    QString m_passwordError;
};
