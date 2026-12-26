// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveLayoutViewModel.h"

#include "CommandRegistry.h"
#include "TileLayoutModel.h"
#include "ToastHub.h"

#include <QVariantMap>

// ---------------------------------------------------------------- list

int ProfileListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ProfileListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row& r = m_rows.at(index.row());
    switch (role) {
    case ProfileIdRole: return r.id;
    case NameRole: return r.name;
    case SectionRole: return r.section;
    case ShortcutRole: return r.shortcut;
    case ActiveRole: return r.active;
    case DirtyRole: return r.dirty;
    case MixedRole: return r.mixed;
    case SharedRole: return r.shared;
    default: return {};
    }
}

QHash<int, QByteArray> ProfileListModel::roleNames() const {
    return {{ProfileIdRole, "profileId"}, {NameRole, "name"},     {SectionRole, "section"},
            {ShortcutRole, "shortcut"},   {ActiveRole, "active"}, {DirtyRole, "dirty"},
            {MixedRole, "mixed"},         {SharedRole, "shared"}};
}

void ProfileListModel::setRows(const QList<Row>& rows) {
    if (rows == m_rows)
        return;
    // Same profiles in the same order: update in place, so the list keeps
    // its delegates and focus.
    bool sameIds = rows.size() == m_rows.size();
    for (int i = 0; sameIds && i < rows.size(); ++i)
        sameIds = rows.at(i).id == m_rows.at(i).id;
    if (sameIds) {
        m_rows = rows;
        emit dataChanged(index(0), index(m_rows.size() - 1));
        return;
    }
    beginResetModel();
    m_rows = rows;
    endResetModel();
    emit countChanged();
}

// ---------------------------------------------------------------- view model

LiveLayoutViewModel::LiveLayoutViewModel(TileLayoutModel* layout, CommandRegistry* commands,
                                         ToastHub* toasts, QObject* parent)
    : QObject(parent), m_layout(layout), m_commands(commands), m_toasts(toasts),
      m_profiles(new ProfileListModel(this)) {
    if (m_layout) {
        for (auto signal : {&TileLayoutModel::layoutChanged, &TileLayoutModel::dirtyChanged,
                            &TileLayoutModel::activeProfileChanged,
                            &TileLayoutModel::activeSiteChanged, &TileLayoutModel::profilesChanged})
            connect(m_layout, signal, this, [this]() {
                emit layoutChanged();
                rebuildProfiles();
                syncCommands();
            });
    }
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, &LiveLayoutViewModel::onCommand);
    rebuildProfiles();
    syncCommands();
}

QVariantList LiveLayoutViewModel::templates() const {
    const QString current = m_layout ? m_layout->templateId() : QString();
    QVariantList out;
    for (const auto& t : TileLayoutModel::templates())
        out.append(QVariantMap{{"id", t.id}, {"label", t.label}, {"current", t.id == current}});
    out.append(QVariantMap{{"id", "custom"},
                           {"label", tr("Custom")},
                           {"current", current == QLatin1String("custom")}});
    return out;
}

QString LiveLayoutViewModel::templateText() const {
    if (!m_layout || m_layout->templateId() == QLatin1String("custom"))
        return tr("Custom");
    return TileLayoutModel::templateFor(m_layout->templateId()).label;
}

void LiveLayoutViewModel::setEditMode(bool on) {
    if (on == m_editMode)
        return;
    m_editMode = on;
    emit editModeChanged();
    syncCommands();
}

bool LiveLayoutViewModel::dirty() const { return m_layout && m_layout->dirty(); }

bool LiveLayoutViewModel::hasProfile() const {
    return m_layout && !m_layout->activeProfileId().isEmpty();
}

QString LiveLayoutViewModel::profileName() const {
    return hasProfile() ? m_layout->profileLabel(m_layout->activeProfileId()) : QString();
}

QString LiveLayoutViewModel::nameOf(const QString& profileId) const {
    return m_layout ? m_layout->profileName(profileId) : QString();
}

void LiveLayoutViewModel::applyTemplate(const QString& id) {
    if (!hasProfile())
        return;
    const int left = m_layout->applyTemplate(id);
    if (left > 0 && m_toasts)
        m_toasts->show(tr("%n camera(s) didn't fit and left the layout. Revert brings them back.",
                          "", left));
}

void LiveLayoutViewModel::save() {
    if (hasProfile() && dirty())
        m_layout->save();
}

void LiveLayoutViewModel::revert() {
    if (hasProfile())
        m_layout->revert();
}

bool LiveLayoutViewModel::saveAs(const QString& name) {
    return hasProfile() && !m_layout->saveAs(name).isEmpty();
}

bool LiveLayoutViewModel::createProfile(const QString& name) {
    if (!m_layout || name.trimmed().isEmpty())
        return false;
    const QString id = m_layout->createProfile(name.trimmed());
    if (id.isEmpty())
        return false;
    m_layout->setActiveProfileId(id);
    return true;
}

void LiveLayoutViewModel::load(const QString& profileId) {
    if (m_layout && !profileId.isEmpty())
        m_layout->setActiveProfileId(profileId);
}

void LiveLayoutViewModel::rename(const QString& profileId, const QString& name) {
    if (m_layout && !name.trimmed().isEmpty())
        m_layout->renameProfile(profileId, name.trimmed());
}

void LiveLayoutViewModel::duplicate(const QString& profileId) {
    if (m_layout)
        m_layout->duplicateProfile(profileId, tr("%1 copy").arg(nameOf(profileId)));
}

void LiveLayoutViewModel::makePersonal(const QString& profileId) {
    if (m_layout)
        m_layout->makePersonal(profileId);
}

void LiveLayoutViewModel::remove(const QString& profileId) {
    if (m_layout)
        m_layout->deleteProfile(profileId);
}

void LiveLayoutViewModel::rebuildProfiles() {
    QList<ProfileListModel::Row> personal, shared, across;
    if (m_layout) {
        const QString active = m_layout->activeProfileId();
        for (const QString& id : m_layout->profileIds()) {
            ProfileListModel::Row row;
            row.id = id;
            row.name = m_layout->profileLabel(id);
            row.active = id == active;
            row.dirty = m_layout->profileDirty(id);
            row.mixed = m_layout->isMixedProfile(id);
            row.shared = m_layout->isSharedProfile(id) ||
                         m_layout->profileSiteId(id) != m_layout->activeSiteId();
            if (row.mixed) {
                row.section = tr("Across sites");
                across.append(row);
            } else if (row.shared) {
                row.section = tr("Shared with site");
                shared.append(row);
            } else {
                row.section = tr("Personal");
                personal.append(row);
            }
        }
    }
    QList<ProfileListModel::Row> rows = personal + shared + across;
    for (int i = 0; i < rows.size() && i < 9; ++i)
        rows[i].shortcut = QString::number(i + 1);
    m_profiles->setRows(rows);
}

void LiveLayoutViewModel::syncCommands() {
    if (!m_commands)
        return;
    const bool profile = hasProfile();
    const QString noProfile = tr("Choose a profile first");
    m_commands->setEnabled(QStringLiteral("layout.grid"), profile, noProfile);
    m_commands->setEnabled(QStringLiteral("layout.edit"), profile, noProfile);
    m_commands->setChecked(QStringLiteral("layout.edit"), m_editMode);
    m_commands->setEnabled(QStringLiteral("layout.save"), profile && dirty(),
                           profile ? tr("No unsaved changes") : noProfile);
    m_commands->setEnabled(QStringLiteral("layout.saveAs"), profile, noProfile);
    m_commands->setEnabled(QStringLiteral("matrix.float"), false,
                           tr("Not available in this version"));
    const auto& rows = m_profiles->rows();
    for (int i = 0; i < 9; ++i)
        m_commands->setEnabled(QStringLiteral("profile.load%1").arg(i + 1), i < rows.size(),
                               tr("No profile %1").arg(i + 1));
}

void LiveLayoutViewModel::onCommand(const QString& id) {
    if (id == QLatin1String("layout.edit"))
        setEditMode(!m_editMode);
    else if (id == QLatin1String("layout.grid"))
        emit templateMenuRequested();
    else if (id == QLatin1String("layout.save"))
        save();
    else if (id == QLatin1String("layout.saveAs"))
        emit saveAsRequested();
    else if (id.startsWith(QLatin1String("profile.load"))) {
        const int index = id.mid(12).toInt() - 1;
        if (index >= 0 && index < m_profiles->rows().size())
            load(m_profiles->rows().at(index).id);
    }
}
