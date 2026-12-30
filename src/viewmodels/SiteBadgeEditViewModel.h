// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "QmlInstance.h"

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class SiteFacts;
class SiteManager;

// Editing a site's badge in Sites: a draft of its short code and colour,
// checked as it is typed, saved through SiteFacts.
class SiteBadgeEditViewModel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SiteBadgeEdit)
    QML_SINGLETON
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY openChanged)
    Q_PROPERTY(QString siteId READ siteId NOTIFY openChanged)
    Q_PROPERTY(QString siteName READ siteName NOTIFY openChanged)
    Q_PROPERTY(QString code READ code WRITE setCode NOTIFY draftChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY draftChanged)
    // Why the code can't be saved, "" when it can.
    Q_PROPERTY(QString errorText READ errorText NOTIFY draftChanged)
    Q_PROPERTY(bool canSave READ canSave NOTIFY draftChanged)
    // The six badge hues: [{color, name, selected}].
    Q_PROPERTY(QVariantList swatches READ swatches NOTIFY draftChanged)

  public:
    static SiteBadgeEditViewModel* create(QQmlEngine*, QJSEngine*) {
        return QmlInstance<SiteBadgeEditViewModel>::get();
    }

    SiteBadgeEditViewModel(SiteFacts* facts, SiteManager* sites, QObject* parent = nullptr);

    bool isOpen() const { return !m_siteId.isEmpty(); }
    QString siteId() const { return m_siteId; }
    QString siteName() const;
    QString code() const { return m_code; }
    void setCode(const QString& code);
    QColor color() const { return m_color; }
    void setColor(const QColor& color);
    QString errorText() const;
    bool canSave() const { return isOpen() && errorText().isEmpty(); }
    QVariantList swatches() const;

    Q_INVOKABLE void open(const QString& siteId);
    Q_INVOKABLE void close();
    Q_INVOKABLE void save();
    // Back to the code and colour the app would give the site.
    Q_INVOKABLE void useDefault();

  signals:
    void openChanged();
    void draftChanged();

  private:
    QPointer<SiteFacts> m_facts;
    QPointer<SiteManager> m_sites;
    QString m_siteId;
    QString m_code;
    QColor m_color;
    bool m_default = false;
};
