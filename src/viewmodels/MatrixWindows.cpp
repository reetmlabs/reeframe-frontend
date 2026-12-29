// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "MatrixWindows.h"

#include "CameraModel.h"
#include "CommandRegistry.h"
#include "LiveLayoutViewModel.h"
#include "TileLayoutModel.h"
#include "ToastHub.h"

#include <QEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QUuid>
#include <QWindow>

namespace {
// Window moves and resizes settle before they are written down.
constexpr int kPlaceSettleMs = 400;
const char* const kCameraWindowName = "cameraWindow";
} // namespace

// ---------------------------------------------------------------- MatrixEntry

MatrixEntry::MatrixEntry(MatrixWindows* owner, TileLayoutModel* layout,
                         const ProfileMatrixRecord& record, bool main)
    : QObject(owner), m_owner(owner), m_layout(layout), m_record(record), m_main(main) {
    m_placeTimer.setSingleShot(true);
    m_placeTimer.setInterval(kPlaceSettleMs);
    connect(&m_placeTimer, &QTimer::timeout, this, &MatrixEntry::rememberPlace);
    if (m_layout) {
        connect(m_layout, &TileLayoutModel::layoutChanged, this, [this] {
            emit layoutChanged();
            emit menusChanged();
        });
        connect(m_layout, &TileLayoutModel::dirtyChanged, m_owner, &MatrixWindows::dirtyChanged);
    }
    connect(m_owner, &MatrixWindows::dirtyChanged, this, &MatrixEntry::dirtyChanged);
}

void MatrixEntry::setRecord(const ProfileMatrixRecord& record) {
    const bool place = record.floating != m_record.floating || record.fullScreen != m_record.fullScreen;
    m_record = record;
    emit nameChanged();
    if (place)
        emit placeChanged();
}

QString MatrixEntry::name() const {
    TileLayoutModel* main = m_owner->mainMatrix()->layout();
    const QString profile = main ? main->profileLabel(m_owner->mainMatrix()->matrixId()) : QString();
    if (m_main)
        return profile;
    for (int i = 0; i < m_owner->rowCount(); ++i)
        if (m_owner->data(m_owner->index(i), MatrixWindows::MatrixRole).value<MatrixEntry*>() == this)
            return tr("%1, matrix %2").arg(profile).arg(i + 1);
    return profile;
}

QString MatrixEntry::title() const {
    const QString n = name();
    return tr("%1 · Reeframe").arg(n.isEmpty() ? tr("Live") : n);
}

QVariantList MatrixEntry::templates() const { return LiveLayoutViewModel::templatesFor(m_layout); }

QString MatrixEntry::templateText() const { return LiveLayoutViewModel::templateTextFor(m_layout); }

bool MatrixEntry::dirty() const { return m_owner->dirty(); }

void MatrixEntry::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}

void MatrixEntry::setTemplateMenuOpen(bool open) {
    open = open && m_record.floating && !m_record.matrixId.isEmpty();
    if (open == m_templateMenuOpen)
        return;
    m_templateMenuOpen = open;
    emit menusChanged();
}

void MatrixEntry::setCameraMenuOpen(bool open) {
    open = open && m_record.floating;
    if (open == m_cameraMenuOpen)
        return;
    m_cameraMenuOpen = open;
    emit menusChanged();
}

QVariantList MatrixEntry::cameraChoices() const {
    QVariantList out;
    QAbstractItemModel* cameras = m_owner->cameras();
    if (!cameras || !m_layout)
        return out;
    for (int i = 0; i < cameras->rowCount(); ++i) {
        const QModelIndex at = cameras->index(i, 0);
        const QString id = at.data(CameraModel::CameraIdRole).toString();
        if (id.isEmpty() || m_layout->hasCameraAssigned(id))
            continue;
        out.append(QVariantMap{{"cameraId", id}, {"name", at.data(CameraModel::CameraNameRole)}});
    }
    return out;
}

int MatrixEntry::cameraCount() const {
    int n = 0;
    if (m_layout)
        for (int i = 0; i < m_layout->rowCount(); ++i)
            n += m_layout->tileById(m_layout->tileIdAt(i)).value(QStringLiteral("cameraId")).toString().isEmpty() ? 0 : 1;
    return n;
}

QString MatrixEntry::removeQuestion() const {
    return tr("Remove %1 and its %n camera(s) from the profile?", "", cameraCount()).arg(name());
}

void MatrixEntry::applyTemplate(const QString& id) {
    if (!m_layout)
        return;
    const int left = m_layout->applyTemplate(id);
    if (left > 0)
        m_owner->toast(tr("%n camera(s) didn't fit and left the layout. Revert brings them back.", "",
                          left));
}

void MatrixEntry::save() { m_owner->saveAll(); }

void MatrixEntry::dock() { m_owner->setFloating(this, false); }

void MatrixEntry::close() {
    if (m_main && !m_owner->attached())
        m_owner->setFloating(this, false);
    else
        m_owner->park(this);
}

void MatrixEntry::open() {
    if (parked())
        m_owner->reopen(this);
    else if (shown() && m_window) {
        m_window->raise();
        m_window->requestActivate();
    }
}

QString MatrixEntry::placeText() const {
    if (!m_record.floating)
        return tr("Main window");
    return m_record.parked ? tr("Closed") : tr("Floating");
}

void MatrixEntry::setParked(bool parked) {
    if (parked == m_record.parked)
        return;
    m_record.parked = parked;
    if (parked) {
        m_record.fullScreen = false;
        setTemplateMenuOpen(false);
        setCameraMenuOpen(false);
    }
    emit placeChanged();
    applyPlace();
}

void MatrixEntry::remove() {
    if (m_main)
        return;
    if (cameraCount() == 0) {
        m_owner->removeMatrix(this);
        return;
    }
    m_removeAsked = true;
    emit removeAskedChanged();
    if (m_window && m_record.floating)
        m_window->requestActivate();
}

void MatrixEntry::answerRemove(bool remove) {
    m_removeAsked = false;
    emit removeAskedChanged();
    if (remove)
        m_owner->removeMatrix(this);
}

void MatrixEntry::addCamera(const QString& cameraId) {
    setCameraMenuOpen(false);
    if (!m_layout || cameraId.isEmpty() || m_layout->hasCameraAssigned(cameraId))
        return;
    for (int i = 0; i < m_layout->rowCount(); ++i) {
        const QString tile = m_layout->tileIdAt(i);
        if (m_layout->tileById(tile).value(QStringLiteral("cameraId")).toString().isEmpty()) {
            m_layout->assignCamera(tile, cameraId);
            return;
        }
    }
    m_layout->assignCamera(m_layout->addTile(), cameraId);
}

void MatrixEntry::attachWindow(QWindow* window) {
    if (m_window == window)
        return;
    if (m_window)
        m_window->removeEventFilter(this);
    m_window = window;
    if (!window)
        return;
    window->installEventFilter(this);
    for (auto signal : {&QWindow::xChanged, &QWindow::yChanged, &QWindow::widthChanged,
                        &QWindow::heightChanged})
        connect(window, signal, &m_placeTimer, qOverload<>(&QTimer::start));
    connect(window, &QWindow::screenChanged, &m_placeTimer, qOverload<>(&QTimer::start));
    applyPlace();
}

void MatrixEntry::setFullScreen(bool fullScreen) {
    fullScreen = fullScreen && m_record.floating;
    if (fullScreen == m_record.fullScreen)
        return;
    m_record.fullScreen = fullScreen;
    emit placeChanged();
    m_owner->persist(this);
    applyPlace();
}

void MatrixEntry::setFloating(bool floating) {
    if (floating == m_record.floating)
        return;
    m_record.floating = floating;
    m_record.parked = false;
    if (!floating) {
        m_record.fullScreen = false;
        setTemplateMenuOpen(false);
        setCameraMenuOpen(false);
    }
    emit placeChanged();
    applyPlace();
}

void MatrixEntry::applyPlace() {
    if (!m_window)
        return;
    if (!shown()) {
        m_window->hide();
        return;
    }
    if (!m_window->isVisible()) {
        // The saved screen if it is still there, otherwise the main screen.
        QScreen* screen = nullptr;
        const auto screens = QGuiApplication::screens();
        for (QScreen* s : screens)
            if (s->name() == m_record.screen)
                screen = s;
        const bool known = screen && m_record.geometry.isValid();
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect area = screen->availableGeometry();
            const QSize size = (m_record.geometry.isValid() ? m_record.geometry.size() : m_window->size())
                                   .boundedTo(area.size());
            QRect place(m_record.geometry.topLeft(), size);
            if (!known || !area.intersects(place))
                place.moveCenter(area.center());
            m_window->setScreen(screen);
            m_window->setGeometry(place);
        }
    }
    if (m_record.fullScreen)
        m_window->showFullScreen();
    else
        m_window->showNormal();
}

void MatrixEntry::rememberPlace() {
    if (!m_window || !shown() || m_window->visibility() != QWindow::Windowed)
        return;
    m_record.geometry = m_window->geometry();
    m_record.screen = m_window->screen() ? m_window->screen()->name() : QString();
    m_owner->persist(this);
}

bool MatrixEntry::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_window && event->type() == QEvent::Close) {
        event->ignore();
        close();
        return true;
    }
    return QObject::eventFilter(watched, event);
}

// ------------------------------------------------------------ CameraWindowList

int CameraWindowList::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant CameraWindowList::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_rows.size())
        return {};
    const Row& r = m_rows.at(index.row());
    const QVariantMap& c = r.camera;
    switch (role) {
    case WindowIdRole: return r.id;
    case CameraIdRole: return c.value("cameraId");
    case CameraNameRole: return c.value("cameraName");
    case RestreamUrlRole: {
        const QString sub = c.value("subRestreamUrl").toString();
        return sub.isEmpty() ? c.value("mainRestreamUrl").toString() : sub;
    }
    case RecordingRole: return c.value("isRecording").toBool();
    case TitleRole: return tr("%1 · Reeframe").arg(c.value("cameraName").toString());
    }
    return {};
}

QHash<int, QByteArray> CameraWindowList::roleNames() const {
    return {{WindowIdRole, "windowId"},       {CameraIdRole, "cameraId"},
            {CameraNameRole, "cameraName"},   {RestreamUrlRole, "restreamUrl"},
            {RecordingRole, "cameraRecording"}, {TitleRole, "windowTitle"}};
}

void CameraWindowList::add(const QVariantMap& camera) {
    beginInsertRows({}, int(m_rows.size()), int(m_rows.size()));
    m_rows.append({m_nextId++, camera});
    endInsertRows();
    emit countChanged();
}

void CameraWindowList::close(int windowId) {
    // Later: the window asking may be the one going away.
    QTimer::singleShot(0, this, [this, windowId] {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (m_rows.at(i).id != windowId)
                continue;
            beginRemoveRows({}, i, i);
            m_rows.removeAt(i);
            endRemoveRows();
            emit countChanged();
            return;
        }
    });
}

void CameraWindowList::closeOldest() {
    if (m_rows.isEmpty())
        return;
    beginRemoveRows({}, 0, 0);
    m_rows.removeFirst();
    endRemoveRows();
    emit countChanged();
}

// --------------------------------------------------------------- MatrixWindows

MatrixWindows::MatrixWindows(AppDatabase* db, TileLayoutModel* main, QObject* parent)
    : QAbstractListModel(parent), m_db(db), m_main(main), m_cameraWindows(new CameraWindowList(this)) {
    m_entries.append(new MatrixEntry(this, main, {}, true));
    if (main) {
        connect(main, &TileLayoutModel::activeProfileChanged, this, &MatrixWindows::rebuild);
        connect(main, &TileLayoutModel::profilesChanged, this, [this] {
            for (MatrixEntry* e : std::as_const(m_entries))
                emit e->nameChanged();
            emit attachedChanged();
        });
    }
    connect(m_cameraWindows, &CameraWindowList::countChanged, this, [this] {
        emit windowsChanged();
        syncCommands();
    });
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        connect(app, &QGuiApplication::focusWindowChanged, this, &MatrixWindows::updateFocus);
    rebuild();
}

int MatrixWindows::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant MatrixWindows::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    MatrixEntry* e = m_entries.at(index.row());
    if (role == MatrixRole)
        return QVariant::fromValue(e);
    if (role == MatrixIdRole)
        return e->matrixId();
    return {};
}

QHash<int, QByteArray> MatrixWindows::roleNames() const {
    return {{MatrixRole, "matrix"}, {MatrixIdRole, "matrixId"}};
}

void MatrixWindows::setCommands(CommandRegistry* commands) {
    m_commands = commands;
    if (commands)
        connect(commands, &CommandRegistry::triggered, this, &MatrixWindows::onCommand);
    syncCommands();
}

void MatrixWindows::setToasts(ToastHub* toasts) { m_toasts = toasts; }

MatrixEntry* MatrixWindows::attached() const {
    for (MatrixEntry* e : m_entries)
        if (!e->floating())
            return e;
    return nullptr;
}

MatrixEntry* MatrixWindows::entry(const QString& matrixId) const {
    for (MatrixEntry* e : m_entries)
        if (e->matrixId() == matrixId)
            return e;
    return nullptr;
}

QString MatrixWindows::note() const {
    if (attached())
        return {};
    int shown = 0;
    for (MatrixEntry* e : m_entries)
        shown += e->shown() ? 1 : 0;
    const QString name = mainMatrix()->name();
    if (shown == 0)
        return tr("%1 has no open window. Matrices opens it again.").arg(name);
    return shown == 1 ? tr("%1 is in its own window.").arg(name)
                      : tr("%1 is in %2 windows.").arg(name).arg(shown);
}

int MatrixWindows::windowCount() const {
    int n = m_cameraWindows->rowCount();
    for (MatrixEntry* e : m_entries)
        n += e->shown() ? 1 : 0;
    return n;
}

bool MatrixWindows::dirty() const {
    for (MatrixEntry* e : m_entries)
        if (e->layout() && e->layout()->dirty())
            return true;
    return false;
}

MatrixEntry* MatrixWindows::focusedFloating() const {
    const QWindow* focus = QGuiApplication::focusWindow();
    for (MatrixEntry* e : m_entries)
        if (focus && e->window() == focus && e->shown())
            return e;
    return nullptr;
}

MatrixEntry* MatrixWindows::activeMatrix() const {
    if (MatrixEntry* e = focusedFloating())
        return e;
    return attached();
}

void MatrixWindows::leaveProfile(const QString& question, std::function<void()> then,
                                 std::function<void()> cancelled) {
    if (!then)
        return;
    if (!dirty()) {
        then();
        return;
    }
    // A question still open is cancelled by the new one.
    if (m_leaveCancelled)
        m_leaveCancelled();
    m_leave = std::move(then);
    m_leaveCancelled = std::move(cancelled);
    m_leaveQuestion = question;
    emit leaveAskedChanged();
}

void MatrixWindows::answerLeave(const QString& answer) {
    std::function<void()> then = std::move(m_leave);
    std::function<void()> cancelled = std::move(m_leaveCancelled);
    m_leave = nullptr;
    m_leaveCancelled = nullptr;
    emit leaveAskedChanged();
    if (!then)
        return;
    if (answer == QLatin1String("save")) {
        saveAll();
    } else if (answer == QLatin1String("discard")) {
        revertAll();
    } else {
        if (cancelled)
            cancelled();
        return;
    }
    then();
}

bool MatrixWindows::requestQuit() {
    if (!dirty())
        return true;
    leaveProfile(tr("Save the changes to %1 before quitting?").arg(mainMatrix()->name()),
                 [] { QCoreApplication::quit(); });
    return false;
}

QString MatrixWindows::limitText() const {
    return tr("At most %1 windows can float at once.").arg(kMaxWindows);
}

void MatrixWindows::toast(const QString& message) const {
    if (m_toasts)
        m_toasts->show(message);
}

void MatrixWindows::persist(MatrixEntry* entry) {
    if (!entry->matrixId().isEmpty() && !entry->record().profileId.isEmpty())
        m_db->saveProfileMatrix(entry->record());
}

void MatrixWindows::rebuild() {
    const QString profile = m_main ? m_main->activeProfileId() : QString();
    const QList<ProfileMatrixRecord> records =
        profile.isEmpty() ? QList<ProfileMatrixRecord>() : m_db->loadProfileMatrices(profile);

    if (m_entries.size() > 1) {
        beginRemoveRows({}, 1, int(m_entries.size()) - 1);
        while (m_entries.size() > 1)
            m_entries.takeLast()->deleteLater();
        endRemoveRows();
    }

    ProfileMatrixRecord own{profile, profile};
    QList<ProfileMatrixRecord> extras;
    for (const ProfileMatrixRecord& r : records) {
        if (r.matrixId == profile)
            own = r;
        else
            extras.append(r);
    }
    // One matrix at most in the main window.
    bool attachedTaken = !own.floating;
    for (ProfileMatrixRecord& r : extras) {
        if (!r.floating && attachedTaken)
            r.floating = true;
        attachedTaken = attachedTaken || !r.floating;
    }
    // A floating window moves to the new profile's place.
    if (mainMatrix()->window() && own.matrixId != mainMatrix()->matrixId())
        mainMatrix()->window()->hide();
    mainMatrix()->setRecord(own);
    mainMatrix()->applyPlace();

    if (!extras.isEmpty()) {
        beginInsertRows({}, 1, int(extras.size()));
        for (const ProfileMatrixRecord& r : std::as_const(extras)) {
            auto* layout = new TileLayoutModel(m_db);
            layout->showMatrix(m_main->activeSiteId(), r.matrixId);
            auto* e = new MatrixEntry(this, layout, r, false);
            layout->setParent(e);
            m_entries.append(e);
        }
        endInsertRows();
    }
    // The profile's windows come first; camera windows give way.
    while (windowCount() > kMaxWindows && m_cameraWindows->rowCount() > 0)
        m_cameraWindows->closeOldest();

    emit attachedChanged();
    emit windowsChanged();
    emit dirtyChanged();
    updateFocus();
    syncCommands();
}

QString MatrixWindows::newMatrix() {
    const QString profile = m_main ? m_main->activeProfileId() : QString();
    if (profile.isEmpty())
        return {};
    if (!canOpenWindow()) {
        toast(limitText());
        return {};
    }
    ProfileMatrixRecord r;
    r.matrixId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    r.profileId = profile;
    for (MatrixEntry* e : std::as_const(m_entries))
        r.position = qMax(r.position, e->record().position + 1);
    r.floating = true;
    m_db->insertTileProfile(r.matrixId, QStringLiteral(""), m_main->profileSiteId(profile));
    m_db->saveProfileMatrix(r);

    auto* layout = new TileLayoutModel(m_db);
    layout->showMatrix(m_main->activeSiteId(), r.matrixId);
    layout->applyTemplate(QStringLiteral("2x2"));
    layout->save();
    const int row = int(m_entries.size());
    beginInsertRows({}, row, row);
    auto* e = new MatrixEntry(this, layout, r, false);
    layout->setParent(e);
    m_entries.append(e);
    endInsertRows();
    emit windowsChanged();
    syncCommands();
    return r.matrixId;
}

void MatrixWindows::openCamera(const QVariantMap& params) {
    if (params.value(QStringLiteral("cameraId")).toString().isEmpty())
        return;
    if (!canOpenWindow()) {
        toast(limitText());
        return;
    }
    m_cameraWindows->add(params);
}

void MatrixWindows::setFloating(MatrixEntry* entry, bool floating) {
    if (!entry || floating == entry->floating() || entry->matrixId().isEmpty())
        return;
    if (floating) {
        if (!canOpenWindow()) {
            toast(limitText());
            return;
        }
        entry->setFloating(true);
    } else {
        // The matrix in the main window takes this one's window, which a
        // parked matrix doesn't have open.
        if (entry->parked() && attached() && !canOpenWindow()) {
            toast(limitText());
            return;
        }
        entry->setFloating(false);
        MatrixEntry* there = nullptr;
        for (MatrixEntry* e : std::as_const(m_entries))
            if (e != entry && !e->floating())
                there = e;
        if (there) {
            ProfileMatrixRecord r = there->record();
            r.floating = true;
            r.geometry = entry->record().geometry;
            r.screen = entry->record().screen;
            there->setRecord(r);
            there->applyPlace();
            persist(there);
        }
    }
    persist(entry);
    emit attachedChanged();
    emit windowsChanged();
    updateFocus();
    syncCommands();
}

void MatrixWindows::setListOpen(bool open) {
    if (open == m_listOpen)
        return;
    m_listOpen = open;
    emit listOpenChanged();
}

void MatrixWindows::openFromList(MatrixEntry* entry) {
    setListOpen(false);
    if (entry)
        entry->open();
}

void MatrixWindows::park(MatrixEntry* entry) {
    if (!entry || !entry->shown())
        return;
    entry->setParked(true);
    persist(entry);
    emit attachedChanged();
    emit windowsChanged();
    updateFocus();
}

void MatrixWindows::reopen(MatrixEntry* entry) {
    if (!entry || !entry->parked())
        return;
    if (!canOpenWindow()) {
        toast(limitText());
        return;
    }
    entry->setParked(false);
    persist(entry);
    if (entry->window())
        entry->window()->requestActivate();
    emit attachedChanged();
    emit windowsChanged();
    updateFocus();
}

void MatrixWindows::removeMatrix(MatrixEntry* entry) {
    if (!entry || entry->isMain())
        return;
    // Later: the window asking is the one going away.
    QPointer<MatrixEntry> guard(entry);
    QTimer::singleShot(0, this, [this, guard] {
        const int row = int(m_entries.indexOf(guard.data()));
        if (!guard || row < 1)
            return;
        m_db->deleteProfileMatrix(guard->matrixId());
        beginRemoveRows({}, row, row);
        m_entries.removeAt(row);
        endRemoveRows();
        guard->deleteLater();
        for (MatrixEntry* e : std::as_const(m_entries))
            emit e->nameChanged();
        emit attachedChanged();
        emit windowsChanged();
        emit dirtyChanged();
        syncCommands();
    });
}

void MatrixWindows::saveAll() {
    for (MatrixEntry* e : std::as_const(m_entries))
        if (e->layout() && e->layout()->dirty())
            e->layout()->save();
}

void MatrixWindows::revertAll() {
    for (MatrixEntry* e : std::as_const(m_entries))
        if (e->layout())
            e->layout()->revert();
}

void MatrixWindows::updateFocus() {
    QWindow* focus = QGuiApplication::focusWindow();
    MatrixEntry* active = focusedFloating();
    bool other = false;
    for (MatrixEntry* e : std::as_const(m_entries))
        other = other || (focus && e->window() == focus);
    // The main window, or nothing focused yet: the matrix shown there.
    if (!active && !other && !(focus && focus->objectName() == QLatin1String(kCameraWindowName)))
        active = attached();
    for (MatrixEntry* e : std::as_const(m_entries))
        e->setActive(e == active);
    syncCommands();
}

void MatrixWindows::syncCommands() {
    if (!m_commands)
        return;
    const bool profile = m_main && !m_main->activeProfileId().isEmpty();
    m_commands->setEnabled(QStringLiteral("matrix.new"), profile && canOpenWindow(),
                           profile ? limitText() : tr("Choose a profile first"));
    const MatrixEntry* target = activeMatrix();
    m_commands->setEnabled(QStringLiteral("matrix.remove"), target && !target->isMain(),
                           tr("The profile's own matrix stays"));
}

void MatrixWindows::onCommand(const QString& id) {
    if (id == QLatin1String("matrix.new"))
        newMatrix();
    else if (id == QLatin1String("matrix.remove"))
        if (MatrixEntry* target = activeMatrix())
            target->remove();
}
