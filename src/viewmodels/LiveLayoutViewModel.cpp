// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "LiveLayoutViewModel.h"

#include "CommandRegistry.h"
#include "MatrixWindows.h"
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
    case DescriptionRole: {
        // For screen readers: "Showing, unsaved changes, key 2".
        QStringList parts;
        if (r.active)
            parts << tr("Showing");
        if (r.dirty)
            parts << tr("unsaved changes");
        if (r.mixed)
            parts << tr("across sites");
        if (!r.shortcut.isEmpty())
            parts << tr("key %1").arg(r.shortcut);
        return parts.join(QStringLiteral(", "));
    }
    default: return {};
    }
}

QHash<int, QByteArray> ProfileListModel::roleNames() const {
    return {{ProfileIdRole, "profileId"}, {NameRole, "name"},     {SectionRole, "section"},
            {ShortcutRole, "shortcut"},   {ActiveRole, "active"}, {DirtyRole, "dirty"},
            {MixedRole, "mixed"},         {SharedRole, "shared"},
            {DescriptionRole, "description"}};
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
        // Profiles added, renamed or switched: the whole list again.
        for (auto signal : {&TileLayoutModel::activeProfileChanged,
                            &TileLayoutModel::activeSiteChanged, &TileLayoutModel::profilesChanged})
            connect(m_layout, signal, this, [this]() {
                emit layoutChanged();
                rebuildProfiles();
                syncCommands();
            });
        // Tile edits only change the loaded profile's row.
        for (auto signal : {&TileLayoutModel::layoutChanged, &TileLayoutModel::dirtyChanged})
            connect(m_layout, signal, this, [this]() {
                emit layoutChanged();
                refreshActiveRow();
                syncCommands();
            });
    }
    if (m_commands)
        connect(m_commands, &CommandRegistry::triggered, this, &LiveLayoutViewModel::onCommand);
    rebuildProfiles();
    syncCommands();
}

QVariantList LiveLayoutViewModel::templates() const { return templatesFor(m_layout); }

QString LiveLayoutViewModel::templateText() const { return templateTextFor(m_layout); }

QVariantList LiveLayoutViewModel::templatesFor(const TileLayoutModel* layout) {
    const QString current = layout ? layout->templateId() : QString();
    QVariantList out;
    for (const auto& t : TileLayoutModel::templates())
        out.append(QVariantMap{{"id", t.id}, {"label", t.label}, {"current", t.id == current}});
    out.append(QVariantMap{{"id", "custom"},
                           {"label", tr("Custom")},
                           {"current", current == QLatin1String("custom")}});
    return out;
}

QString LiveLayoutViewModel::templateTextFor(const TileLayoutModel* layout) {
    if (!layout || layout->templateId() == QLatin1String("custom"))
        return tr("Custom");
    return TileLayoutModel::templateFor(layout->templateId()).label;
}

void LiveLayoutViewModel::setWindows(MatrixWindows* windows) {
    m_windows = windows;
    if (windows) {
        connect(windows->mainMatrix(), &MatrixEntry::placeChanged, this, [this] {
            emit floatingChanged();
            syncCommands();
        });
        connect(windows, &MatrixWindows::dirtyChanged, this, [this] {
            emit layoutChanged();
            refreshActiveRow();
            syncCommands();
        });
        connect(windows, &MatrixWindows::windowsChanged, this, &LiveLayoutViewModel::syncCommands);
    }
    emit floatingChanged();
    syncCommands();
}

bool LiveLayoutViewModel::floating() const { return m_windows && m_windows->mainMatrix()->floating(); }

bool LiveLayoutViewModel::floatFullScreen() const {
    return m_windows && m_windows->mainMatrix()->fullScreen();
}

void LiveLayoutViewModel::setEditMode(bool on) {
    if (on == m_editMode)
        return;
    m_editMode = on;
    emit editModeChanged();
    syncCommands();
}

bool LiveLayoutViewModel::dirty() const {
    return m_windows ? m_windows->dirty() : m_layout && m_layout->dirty();
}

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
    if (!hasProfile() || !dirty())
        return;
    if (m_windows)
        m_windows->saveAll();
    else
        m_layout->save();
}

void LiveLayoutViewModel::revert() {
    if (!hasProfile())
        return;
    if (m_windows)
        m_windows->revertAll();
    else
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
    load(id);
    return true;
}

void LiveLayoutViewModel::load(const QString& profileId) {
    if (!m_layout || profileId.isEmpty() || profileId == m_layout->activeProfileId())
        return;
    QPointer<TileLayoutModel> layout = m_layout;
    auto open = [layout, profileId] {
        if (layout)
            layout->setActiveProfileId(profileId);
    };
    if (m_windows)
        m_windows->leaveProfile(tr("Save the changes to %1 before opening %2?")
                                    .arg(nameOf(m_layout->activeProfileId()), nameOf(profileId)),
                                open);
    else
        open();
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

void LiveLayoutViewModel::refreshActiveRow() {
    if (!m_layout)
        return;
    const QString active = m_layout->activeProfileId();
    QList<ProfileListModel::Row> rows = m_profiles->rows();
    for (ProfileListModel::Row& row : rows) {
        if (row.id != active)
            continue;
        const bool mixed = m_layout->isMixedProfile(active);
        // Becoming mixed moves the row to another section.
        if (mixed != row.mixed) {
            rebuildProfiles();
            return;
        }
        row.dirty = dirty();
        m_profiles->setRows(rows);
        return;
    }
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
    const bool canFloat = floating() || (m_windows && m_windows->canOpenWindow());
    m_commands->setEnabled(QStringLiteral("matrix.float"), profile && canFloat,
                           !profile ? noProfile : m_windows ? m_windows->limitText() : QString());
    m_commands->setChecked(QStringLiteral("matrix.float"), floating());
    const auto& rows = m_profiles->rows();
    for (int i = 0; i < 9; ++i)
        m_commands->setEnabled(QStringLiteral("profile.load%1").arg(i + 1), i < rows.size(),
                               tr("No profile %1").arg(i + 1));
}

void LiveLayoutViewModel::onCommand(const QString& id) {
    if (id == QLatin1String("layout.edit"))
        setEditMode(!m_editMode);
    else if (id == QLatin1String("layout.grid")) {
        // The menu of the window that has the focus.
        if (MatrixEntry* focused = m_windows ? m_windows->focusedFloating() : nullptr)
            focused->setTemplateMenuOpen(true);
        else
            setTemplateMenuOpen(true);
    }
    else if (id == QLatin1String("layout.save"))
        save();
    else if (id == QLatin1String("layout.saveAs"))
        requestSaveAs();
    else if (id == QLatin1String("matrix.float"))
        setFloating(!floating());
    else if (id.startsWith(QLatin1String("profile.load"))) {
        const int index = id.mid(12).toInt() - 1;
        if (index >= 0 && index < m_profiles->rows().size())
            load(m_profiles->rows().at(index).id);
    }
}

// ---------------------------------------------------------------- window

void LiveLayoutViewModel::setFloating(bool floating) {
    if (m_windows)
        m_windows->setFloating(m_windows->mainMatrix(), floating);
}

void LiveLayoutViewModel::setFloatFullScreen(bool fullScreen) {
    if (m_windows)
        m_windows->mainMatrix()->setFullScreen(fullScreen);
}

QString LiveLayoutViewModel::floatTitle() const {
    const QString name = profileName().isEmpty() ? tr("Live") : profileName();
    return tr("%1 · Reeframe").arg(name);
}

// ---------------------------------------------------------------- dialogs

void LiveLayoutViewModel::setTemplateMenuOpen(bool open) {
    open = open && hasProfile();
    if (open == m_templateMenuOpen)
        return;
    m_templateMenuOpen = open;
    emit dialogsChanged();
}

QString LiveLayoutViewModel::nameDialogTitle() const {
    if (m_nameDialog == QLatin1String("rename"))
        return tr("Rename profile");
    if (m_nameDialog == QLatin1String("saveAs"))
        return tr("Save profile as");
    return tr("New profile");
}

QString LiveLayoutViewModel::nameDialogAction() const {
    if (m_nameDialog == QLatin1String("rename"))
        return tr("Rename");
    if (m_nameDialog == QLatin1String("saveAs"))
        return tr("Save");
    return tr("Create");
}

QString LiveLayoutViewModel::nameDialogInitial() const {
    if (m_nameDialog == QLatin1String("rename"))
        return nameOf(m_nameProfile);
    if (m_nameDialog == QLatin1String("saveAs") && hasProfile())
        return tr("%1 copy").arg(nameOf(m_layout->activeProfileId()));
    return {};
}

void LiveLayoutViewModel::requestCreate() {
    if (!m_layout || m_layout->activeSiteId().isEmpty())
        return;
    m_nameDialog = QStringLiteral("create");
    emit dialogsChanged();
}

void LiveLayoutViewModel::requestRename(const QString& profileId) {
    m_nameDialog = QStringLiteral("rename");
    m_nameProfile = profileId;
    emit dialogsChanged();
}

void LiveLayoutViewModel::requestSaveAs() {
    if (!hasProfile())
        return;
    m_nameDialog = QStringLiteral("saveAs");
    emit dialogsChanged();
}

bool LiveLayoutViewModel::submitName(const QString& name) {
    if (name.trimmed().isEmpty())
        return false;
    bool done = true;
    if (m_nameDialog == QLatin1String("create"))
        done = createProfile(name);
    else if (m_nameDialog == QLatin1String("rename"))
        rename(m_nameProfile, name);
    else if (m_nameDialog == QLatin1String("saveAs"))
        done = saveAs(name);
    if (done)
        closeNameDialog();
    return done;
}

void LiveLayoutViewModel::closeNameDialog() {
    if (m_nameDialog.isEmpty())
        return;
    m_nameDialog.clear();
    m_nameProfile.clear();
    emit dialogsChanged();
}

QString LiveLayoutViewModel::deleteMessage() const {
    return tr("Delete \"%1\"? Its tiles go with it.").arg(nameOf(m_deleteId));
}

void LiveLayoutViewModel::requestDelete(const QString& profileId) {
    m_deleteId = profileId;
    emit dialogsChanged();
}

void LiveLayoutViewModel::confirmDelete() {
    const QString id = m_deleteId;
    closeDelete();
    if (!id.isEmpty())
        remove(id);
}

void LiveLayoutViewModel::closeDelete() {
    if (m_deleteId.isEmpty())
        return;
    m_deleteId.clear();
    emit dialogsChanged();
}

void LiveLayoutViewModel::requestShare(const QString& profileId) {
    m_shareId = profileId;
    emit dialogsChanged();
}

void LiveLayoutViewModel::shareWith(const QString& siteId) {
    if (m_layout && !m_shareId.isEmpty() && !siteId.isEmpty())
        m_layout->assignProfileToSite(m_shareId, siteId);
    closeShare();
}

void LiveLayoutViewModel::closeShare() {
    if (m_shareId.isEmpty())
        return;
    m_shareId.clear();
    emit dialogsChanged();
}
