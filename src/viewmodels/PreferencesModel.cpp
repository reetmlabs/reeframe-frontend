// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "PreferencesModel.h"
#include "ApiError.h"
#include "AppPrefs.h"
#include "BackendClient.h"
#include "CommandRegistry.h"
#include "CoordinatorManager.h"
#include "EventTypes.h"
#include "OverlayPrefs.h"
#include "SiteManager.h"
#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QRestReply>
#include <QScreen>
#include <QSysInfo>

namespace {

struct Section {
    const char* id;
    const char* title;
    const char* icon;
    const char* subtitle;
};

const QList<Section>& sectionList() {
    static const QList<Section> list{
        {"appearance", QT_TRANSLATE_NOOP("PreferencesModel", "Appearance"), "palette",
         QT_TRANSLATE_NOOP("PreferencesModel", "Colours and the size of everything.")},
        {"live", QT_TRANSLATE_NOOP("PreferencesModel", "Live view"), "layout-grid",
         QT_TRANSLATE_NOOP("PreferencesModel", "How tiles look.")},
        {"playback", QT_TRANSLATE_NOOP("PreferencesModel", "Playback"), "history",
         QT_TRANSLATE_NOOP("PreferencesModel", "Moving through recordings.")},
        {"keyboard", QT_TRANSLATE_NOOP("PreferencesModel", "Keyboard"), "keyboard",
         QT_TRANSLATE_NOOP("PreferencesModel", "Every shortcut. F1 shows them anywhere.")},
        {"notifications", QT_TRANSLATE_NOOP("PreferencesModel", "Notifications"), "bell",
         QT_TRANSLATE_NOOP("PreferencesModel", "Which events reach you outside the Events area.")},
        {"account", QT_TRANSLATE_NOOP("PreferencesModel", "Account"), "user",
         QT_TRANSLATE_NOOP("PreferencesModel", "You on the active site.")},
        {"license", QT_TRANSLATE_NOOP("PreferencesModel", "License"), "key",
         QT_TRANSLATE_NOOP("PreferencesModel", "What the active site's server is licensed for.")},
        {"about", QT_TRANSLATE_NOOP("PreferencesModel", "About"), "info-circle",
         QT_TRANSLATE_NOOP("PreferencesModel", "Versions and licenses.")},
    };
    return list;
}

QString sectionTitle(const QString& id) {
    for (const Section& s : sectionList())
        if (id == QLatin1String(s.id))
            return QCoreApplication::translate("PreferencesModel", s.title);
    return {};
}

QVariantMap option(const QVariant& value, const QString& text) {
    return {{"value", value}, {"text", text}};
}

} // namespace

PreferencesModel::PreferencesModel(AppPrefs* app, OverlayPrefs* overlay, SiteManager* sites,
                                   CommandRegistry* commands, QObject* parent)
    : QAbstractListModel(parent), m_app(app), m_overlay(overlay), m_sites(sites),
      m_commands(commands) {
    // Values are read when drawn: a change only needs the rows redrawn.
    auto refresh = [this] {
        if (!m_rows.isEmpty())
            emit dataChanged(index(0), index(int(m_rows.size()) - 1), {ValueRole, IndexRole});
    };
    if (m_app)
        connect(m_app, &AppPrefs::changed, this, refresh);
    if (m_overlay) {
        // Choosing "Custom text" for a slot adds its text row.
        for (auto signal : {&OverlayPrefs::slotTlChanged, &OverlayPrefs::slotTcChanged,
                            &OverlayPrefs::slotTrChanged, &OverlayPrefs::slotBlChanged,
                            &OverlayPrefs::slotBcChanged, &OverlayPrefs::slotBrChanged})
            connect(m_overlay, signal, this, &PreferencesModel::rebuild);
        for (auto signal : {&OverlayPrefs::customTlChanged, &OverlayPrefs::customTcChanged,
                            &OverlayPrefs::customTrChanged, &OverlayPrefs::customBlChanged,
                            &OverlayPrefs::customBcChanged, &OverlayPrefs::customBrChanged,
                            &OverlayPrefs::fontSizeChanged, &OverlayPrefs::textColorChanged,
                            &OverlayPrefs::bgOpacityChanged, &OverlayPrefs::headerShowCloseChanged,
                            &OverlayPrefs::headerShowExpandChanged, &OverlayPrefs::siteBadgeChanged})
            connect(m_overlay, signal, this, refresh);
    }
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, [this](const QString& id) {
            if (id == QLatin1String("settings.open"))
                setOpen(true);
        });
    if (m_sites)
        connect(m_sites, &SiteManager::activeSiteChanged, this, [this] {
            if (m_open) {
                fetchLicense();
                rebuild();
            }
        });
    rebuild();
}

BackendClient* PreferencesModel::client() const {
    return m_sites ? m_sites->clientForSite(m_sites->activeSiteId()) : nullptr;
}

int PreferencesModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant PreferencesModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row& r = m_rows.at(index.row());
    switch (role) {
    case KeyRole: return r.key;
    case KindRole: return r.kind;
    case TitleRole: return r.title;
    case DescriptionRole: return r.description;
    case ValueRole: return valueOf(r);
    case OptionsRole: return r.options;
    case EnabledRole: return r.enabled;
    case SectionTitleRole: return m_sectionTitlesShown.value(index.row());
    case OptionTextsRole: {
        QStringList texts;
        for (const QVariant& o : r.options)
            texts << o.toMap().value("text").toString();
        return texts;
    }
    case IndexRole: {
        const QVariant v = valueOf(r);
        for (int i = 0; i < r.options.size(); ++i) {
            const QVariant ov = r.options.at(i).toMap().value("value");
            // Numbers differ in type between the stores and the options: 12 vs 12.0.
            if (ov == v || (ov.typeId() != QMetaType::QString && v.typeId() != QMetaType::QString &&
                            qFuzzyCompare(1.0 + ov.toDouble(), 1.0 + v.toDouble())))
                return i;
        }
        return -1;
    }
    default: return {};
    }
}

QHash<int, QByteArray> PreferencesModel::roleNames() const {
    return {{KeyRole, "key"},         {KindRole, "kind"},       {TitleRole, "title"},
            {DescriptionRole, "description"}, {ValueRole, "value"}, {OptionsRole, "options"},
            {EnabledRole, "rowEnabled"}, {SectionTitleRole, "sectionTitle"},
            {OptionTextsRole, "optionTexts"}, {IndexRole, "valueIndex"}};
}

void PreferencesModel::setOpen(bool open) {
    if (m_open == open)
        return;
    m_open = open;
    if (open) {
        fetchLicense();
        rebuild();
    } else {
        setQuery({});
        setPasswordOpen(false);
    }
    emit openChanged();
}

QVariantList PreferencesModel::sections() const {
    QVariantList out;
    const QList<Row> rows = m_query.isEmpty() ? QList<Row>{} : allRows();
    for (const Section& s : sectionList()) {
        bool matches = m_query.isEmpty();
        for (const Row& r : rows)
            matches = matches || (r.section == QLatin1String(s.id) &&
                                  (r.title.contains(m_query, Qt::CaseInsensitive) ||
                                   r.description.contains(m_query, Qt::CaseInsensitive)));
        out << QVariantMap{{"id", QLatin1String(s.id)},
                           {"title", QCoreApplication::translate("PreferencesModel", s.title)},
                           {"icon", QLatin1String(s.icon)},
                           {"matches", matches}};
    }
    return out;
}

void PreferencesModel::setCurrent(const QString& id) {
    if (m_current == id && m_query.isEmpty())
        return;
    m_current = id;
    m_query.clear();
    rebuild();
}

void PreferencesModel::setQuery(const QString& query) {
    if (m_query == query)
        return;
    m_query = query;
    rebuild();
}

QString PreferencesModel::heading() const {
    if (!m_query.isEmpty())
        return m_rows.isEmpty() ? tr("No setting matches \"%1\"").arg(m_query)
                                : tr("Settings matching \"%1\"").arg(m_query);
    return sectionTitle(m_current);
}

QString PreferencesModel::subheading() const {
    if (!m_query.isEmpty())
        return {};
    for (const Section& s : sectionList())
        if (m_current == QLatin1String(s.id))
            return QCoreApplication::translate("PreferencesModel", s.subtitle);
    return {};
}

QList<PreferencesModel::Row> PreferencesModel::allRows() const {
    QList<Row> rows;
    auto add = [&rows](const QString& section, const QString& key, const QString& kind,
                       const QString& title, const QString& description = {},
                       const QVariantList& options = {}, const QVariant& value = {}) {
        rows << Row{key, section, kind, title, description, options, value, true};
    };

    // Appearance
    add("appearance", "app:theme", "choice", tr("Theme"), tr("Dark suits a control room."),
        {option("dark", tr("Dark")), option("light", tr("Light")),
         option("high-contrast", tr("High contrast"))});
    add("appearance", "app:interfaceSize", "choice", tr("Interface size"),
        tr("Text and controls, on top of the screen's own scaling."),
        {option(0, tr("Small")), option(1, tr("Default")), option(2, tr("Large"))});

    // Live view
    add("live", "app:nameStrip", "switch", tr("Name strip on tiles"),
        tr("Camera name and time at the bottom of each tile"));
    add("live", "overlay:siteBadge", "combo", tr("Site name on tiles"),
        tr("For layouts with cameras of more than one site"),
        {option("auto", tr("When the layout mixes sites")), option("always", tr("Always")),
         option("never", tr("Never"))});
    add("live", "overlay:headerShowClose", "switch", tr("Close button on tiles"),
        tr("Shown when the pointer is over a tile"));
    add("live", "overlay:headerShowExpand", "switch", tr("Enlarge button on tiles"),
        tr("Shown when the pointer is over a tile"));
    const QVariantList slotOptions{option("none", tr("None")), option("timestamp", tr("Time")),
                                   option("location", tr("Location")),
                                   option("custom", tr("Custom text"))};
    const QList<std::pair<const char*, QString>> slotNames{
        {"Tl", tr("Top left")},    {"Tc", tr("Top centre")},    {"Tr", tr("Top right")},
        {"Bl", tr("Bottom left")}, {"Bc", tr("Bottom centre")}, {"Br", tr("Bottom right")}};
    for (const auto& [suffix, title] : slotNames)
        add("live", QStringLiteral("overlay:slot") + QLatin1String(suffix), "slot", title,
            tr("Overlay text"), slotOptions);
    for (const auto& [suffix, title] : slotNames)
        if (m_overlay && m_overlay->property((QByteArray("slot") + suffix).constData()) == QLatin1String("custom"))
            add("live", QStringLiteral("overlay:custom") + QLatin1String(suffix), "text",
                tr("%1 text").arg(title), tr("Shown on every tile"));
    add("live", "overlay:fontSize", "choice", tr("Overlay text size"), {},
        {option(10, tr("Small")), option(12, tr("Medium")), option(14, tr("Large"))});
    add("live", "overlay:textColor", "swatch", tr("Overlay text colour"), {},
        {option("#ffffff", tr("White")), option("#cccccc", tr("Grey")),
         option("#ffee55", tr("Yellow")), option("#44ddff", tr("Cyan"))});
    add("live", "overlay:bgOpacity", "choice", tr("Overlay background"),
        tr("How dark the band behind overlay text is"),
        {option(0.0, tr("None")), option(0.4, "40 %"), option(0.6, "60 %"), option(0.8, "80 %")});

    // Playback
    add("playback", "app:jumpSeconds", "choice", tr("Jump step"),
        tr("How far Shift+Left and Shift+Right move"),
        {option(5, tr("5 s")), option(10, tr("10 s")), option(30, tr("30 s")), option(60, tr("1 min"))});

    // Keyboard: the shortcut sheet, one row per command.
    if (m_commands)
        for (const QVariant& g : m_commands->shortcutSheet()) {
            const QVariantMap group = g.toMap();
            for (const QVariant& c : group.value("rows").toList()) {
                const QVariantMap cmd = c.toMap();
                QStringList keys;
                for (const QVariant& k : cmd.value("keys").toList())
                    keys << k.toStringList().join(QLatin1Char('+'));
                add("keyboard", "command:" + cmd.value("commandId").toString(), "shortcut",
                    cmd.value("text").toString(), group.value("title").toString(), {},
                    keys.join(QStringLiteral("  or  ")));
            }
        }

    // Notifications
    add("notifications", "app:notifyDesktop", "switch", tr("Desktop notifications"),
        tr("When the app is in the background or minimised"));
    add("notifications", "app:notifySound", "switch", tr("Sound"),
        tr("A short sound with each notification"));
    for (const EventTypes::Group& g : EventTypes::groups())
        add("notifications", QStringLiteral("notify:") + QLatin1String(g.id), "switch",
            EventTypes::title(g), tr("Notify about %1 events").arg(EventTypes::title(g).toLower()));

    // Account
    BackendClient* c = client();
    if (c && c->hasSession()) {
        QString role = c->role();
        if (!role.isEmpty())
            role[0] = role[0].toUpper();
        add("account", "account:user", "info", tr("Signed in as"),
            m_sites ? m_sites->activeSiteName() : QString(), {},
            role.isEmpty() ? c->username() : tr("%1 (%2)").arg(c->username(), role));
        const bool viaCoordinator = m_sites && !m_sites->activeSiteCoordinatorUrl().isEmpty();
        if (!viaCoordinator)
            add("account", "account:password", "action", tr("Password"),
                tr("Changes your password on this site's server"), {}, tr("Change password"));
        add("account", "account:signOut", "action", tr("Sign out"),
            viaCoordinator ? tr("Signs out of the Coordinator on this computer")
                           : tr("Signs out of this site on this computer"),
            {}, tr("Sign out"));
    } else {
        add("account", "account:none", "info", tr("Not signed in"),
            tr("Sign in from the account menu in the top bar."));
    }

    // License: what the server says, display only.
    if (m_license.isEmpty()) {
        add("license", "license:none", "info", tr("Edition"),
            tr("Connect to a site to see its license."), {}, tr("Unknown"));
    } else {
        const bool pro = m_license["edition"].toString() == QLatin1String("pro");
        add("license", "license:edition", "info", tr("Edition"), {}, {},
            pro ? tr("Pro") : tr("Community"));
        const QString until = m_license["valid_until"].toString();
        if (pro)
            add("license", "license:until", "info", tr("Valid until"), {}, {},
                until.isEmpty() ? tr("Does not expire")
                                : QLocale().toString(QDateTime::fromString(until, Qt::ISODate).toLocalTime().date(),
                                                     QLocale::LongFormat));
        QStringList features;
        for (const QJsonValue& f : m_license["features"].toArray())
            features << f.toString();
        add("license", "license:features", "info", tr("Pro features"), {}, {},
            features.isEmpty() ? tr("None") : features.join(QStringLiteral(", ")));
    }

    // About. The logo row has no title, so a search never lists it.
    add("about", "about:brand", "brand", {}, {}, {}, QString());
    add("about", "about:version", "info", tr("Reeframe"), {}, {},
        tr("Version %1").arg(QCoreApplication::applicationVersion()));
    if (c && !c->version().isEmpty())
        add("about", "about:server", "info",
            m_sites ? tr("%1 server").arg(m_sites->activeSiteName()) : tr("Site server"), {}, {},
            tr("Version %1").arg(c->version()));
    add("about", "about:qt", "info", tr("Qt"),
        tr("GNU LGPL v3, linked dynamically; the Qt libraries can be replaced with a compatible version."),
        {}, QString::fromLatin1(qVersion()));
    add("about", "about:icons", "info", tr("Tabler Icons"), tr("MIT License"), {}, QString());
    add("about", "about:font", "info", tr("Inter"), tr("SIL Open Font License 1.1"), {}, QString());
    add("about", "about:diagnostics", "action", tr("Diagnostics"),
        tr("Versions, screen and sites, for a support request. No passwords."), {},
        tr("Copy diagnostics"));
    return rows;
}

QVariant PreferencesModel::valueOf(const Row& row) const {
    const QString store = row.key.section(QLatin1Char(':'), 0, 0);
    const QByteArray name = row.key.section(QLatin1Char(':'), 1).toLatin1();
    if (store == QLatin1String("app") && m_app)
        return m_app->property(name.constData());
    if (store == QLatin1String("overlay") && m_overlay)
        return m_overlay->property(name.constData());
    if (store == QLatin1String("notify") && m_app)
        return m_app->notifyTypes().contains(QString::fromLatin1(name));
    return row.value;
}

void PreferencesModel::setValue(const QString& key, const QVariant& value) {
    const QString store = key.section(QLatin1Char(':'), 0, 0);
    const QByteArray name = key.section(QLatin1Char(':'), 1).toLatin1();
    if (store == QLatin1String("app") && m_app)
        m_app->setProperty(name.constData(), value);
    else if (store == QLatin1String("overlay") && m_overlay)
        m_overlay->setProperty(name.constData(), value);
    else if (store == QLatin1String("notify") && m_app)
        m_app->setNotifyType(QString::fromLatin1(name), value.toBool());
}

void PreferencesModel::choose(int row, int option) {
    if (row < 0 || row >= m_rows.size() || option < 0 || option >= m_rows.at(row).options.size())
        return;
    setValue(m_rows.at(row).key, m_rows.at(row).options.at(option).toMap().value("value"));
}

void PreferencesModel::rebuild() {
    QList<Row> rows;
    for (const Row& r : allRows())
        if (m_query.isEmpty() ? r.section == m_current
                              : r.title.contains(m_query, Qt::CaseInsensitive) ||
                                    r.description.contains(m_query, Qt::CaseInsensitive))
            rows << r;
    beginResetModel();
    m_rows = rows;
    m_sectionTitlesShown.clear();
    QString last;
    for (const Row& r : std::as_const(m_rows)) {
        m_sectionTitlesShown << (!m_query.isEmpty() && r.section != last ? sectionTitle(r.section) : QString());
        last = r.section;
    }
    endResetModel();
    emit rowsRebuilt();
}

void PreferencesModel::fetchLicense() {
    BackendClient* c = client();
    if (!c || !c->hasSession()) {
        m_license = {};
        return;
    }
    c->get(QStringLiteral("/system/license"), this, [this](QRestReply& reply) {
        m_license = reply.isSuccess() ? QJsonDocument::fromJson(reply.readBody()).object() : QJsonObject{};
        if (m_current == QLatin1String("license") || !m_query.isEmpty())
            rebuild();
    });
}

void PreferencesModel::activate(const QString& key) {
    if (key == QLatin1String("about:diagnostics")) {
        QGuiApplication::clipboard()->setText(diagnostics());
        emit toast(tr("Diagnostics copied."));
    } else if (key == QLatin1String("account:password")) {
        setPasswordOpen(true);
    } else if (key == QLatin1String("account:signOut")) {
        const QString coordinator = m_sites ? m_sites->activeSiteCoordinatorUrl() : QString();
        if (!coordinator.isEmpty()) {
            if (auto* cm = QmlInstance<CoordinatorManager>::find())
                cm->logout(coordinator);
        } else if (BackendClient* c = client()) {
            c->logout();
        }
        setOpen(false);
    }
}

void PreferencesModel::setPasswordOpen(bool open) {
    if (m_passwordOpen == open)
        return;
    m_passwordOpen = open;
    m_passwordError.clear();
    emit passwordChanged();
}

void PreferencesModel::changePassword(const QString& current, const QString& next,
                                      const QString& again) {
    m_passwordError.clear();
    if (current.isEmpty())
        m_passwordError = tr("Enter your current password.");
    else if (next.size() < 8)
        m_passwordError = tr("The new password needs at least 8 characters.");
    else if (next != again)
        m_passwordError = tr("The new passwords don't match.");
    BackendClient* c = client();
    if (m_passwordError.isEmpty() && (!c || !c->hasSession()))
        m_passwordError = tr("Not signed in.");
    if (!m_passwordError.isEmpty()) {
        emit passwordChanged();
        return;
    }
    m_passwordBusy = true;
    emit passwordChanged();
    QPointer<BackendClient> client = c;
    c->get(QStringLiteral("/auth/me"), this, [this, client, current, next](QRestReply& me) {
        const QString id = QJsonDocument::fromJson(me.readBody())["id"].toString();
        if (!me.isSuccess() || id.isEmpty() || !client) {
            m_passwordBusy = false;
            m_passwordError = tr("Could not reach the server.");
            emit passwordChanged();
            return;
        }
        const QJsonObject body{{"current_password", current}, {"password", next}};
        client->patch("/users/" + id, QJsonDocument(body), this, [this](QRestReply& reply) {
            m_passwordBusy = false;
            if (!reply.isSuccess()) {
                m_passwordError = ApiError::fromReply(reply).text();
                emit passwordChanged();
                return;
            }
            setPasswordOpen(false);
            emit passwordChanged();
            emit toast(tr("Password changed."));
        });
    });
}

QString PreferencesModel::diagnostics() const {
    QStringList lines;
    lines << QStringLiteral("Reeframe %1").arg(QCoreApplication::applicationVersion())
          << QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion()))
          << QStringLiteral("OS %1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture())
          << QStringLiteral("Platform %1").arg(QGuiApplication::platformName());
    if (const QScreen* s = QGuiApplication::primaryScreen())
        lines << QStringLiteral("Screen %1x%2 at %3x")
                     .arg(s->size().width()).arg(s->size().height()).arg(s->devicePixelRatio());
    if (m_sites) {
        lines << QStringLiteral("Sites %1").arg(m_sites->rowCount());
        if (BackendClient* c = client())
            lines << QStringLiteral("Active site server %1").arg(c->version());
    }
    if (!m_license.isEmpty())
        lines << QStringLiteral("Edition %1").arg(m_license["edition"].toString());
    return lines.join(QLatin1Char('\n'));
}
