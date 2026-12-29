// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include "AppDatabase.h"
#include "QmlInstance.h"

#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QVariantMap>
#include <QWindow>
#include <QtQml/qqmlregistration.h>

#include <functional>

class CommandRegistry;
class MatrixWindows;
class TileLayoutModel;
class ToastHub;

// One matrix of the loaded profile: the profile's own, which the main window
// shows unless it floats, or an extra one. Where its window is, and whether
// it floats, is remembered at once; its tiles are saved with the profile.
// Closing its window parks it: it stays in the profile, hidden, until the
// Matrices list opens it again. Only Remove matrix takes an extra one away.
class MatrixEntry : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MatrixEntry)
    QML_UNCREATABLE("Matrices makes them")
    Q_PROPERTY(QString matrixId READ matrixId NOTIFY nameChanged)
    Q_PROPERTY(TileLayoutModel* layout READ layout CONSTANT)
    // The profile's own matrix, which can't be removed.
    Q_PROPERTY(bool main READ isMain CONSTANT)
    Q_PROPERTY(bool floating READ floating NOTIFY placeChanged)
    // Its window is closed; it stays in the profile.
    Q_PROPERTY(bool parked READ parked NOTIFY placeChanged)
    // Where it is, for the Matrices list: "Main window", "Floating" or "Closed".
    Q_PROPERTY(QString placeText READ placeText NOTIFY placeChanged)
    Q_PROPERTY(bool fullScreen READ fullScreen WRITE setFullScreen NOTIFY placeChanged)
    // "Default" or "Default, matrix 2", and the window title.
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString title READ title NOTIFY nameChanged)
    // [{id, label, current}] for its Grid template menu.
    Q_PROPERTY(QVariantList templates READ templates NOTIFY layoutChanged)
    Q_PROPERTY(QString templateText READ templateText NOTIFY layoutChanged)
    // The profile has unsaved changes, in this matrix or another.
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    // In the focused window: its tile keys work.
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool templateMenuOpen READ templateMenuOpen WRITE setTemplateMenuOpen NOTIFY menusChanged)
    Q_PROPERTY(bool cameraMenuOpen READ cameraMenuOpen WRITE setCameraMenuOpen NOTIFY menusChanged)
    // [{cameraId, name}] the active site's cameras not on this matrix.
    Q_PROPERTY(QVariantList cameraChoices READ cameraChoices NOTIFY menusChanged)
    // Remove matrix waits for a yes while the matrix has cameras.
    Q_PROPERTY(bool removeAsked READ removeAsked NOTIFY removeAskedChanged)
    Q_PROPERTY(QString removeQuestion READ removeQuestion NOTIFY removeAskedChanged)

  public:
    MatrixEntry(MatrixWindows* owner, TileLayoutModel* layout, const ProfileMatrixRecord& record,
                bool main);

    QString matrixId() const { return m_record.matrixId; }
    TileLayoutModel* layout() const { return m_layout; }
    bool isMain() const { return m_main; }
    bool floating() const { return m_record.floating; }
    bool parked() const { return m_record.floating && m_record.parked; }
    // Floating with its window open.
    bool shown() const { return m_record.floating && !m_record.parked; }
    QString placeText() const;
    bool fullScreen() const { return m_record.fullScreen; }
    void setFullScreen(bool fullScreen);
    QString name() const;
    QString title() const;
    QVariantList templates() const;
    QString templateText() const;
    bool dirty() const;
    bool active() const { return m_active; }
    bool templateMenuOpen() const { return m_templateMenuOpen; }
    void setTemplateMenuOpen(bool open);
    bool cameraMenuOpen() const { return m_cameraMenuOpen; }
    void setCameraMenuOpen(bool open);
    QVariantList cameraChoices() const;
    bool removeAsked() const { return m_removeAsked; }
    QString removeQuestion() const;
    int cameraCount() const;

    Q_INVOKABLE void applyTemplate(const QString& id);
    // Saves the whole profile.
    Q_INVOKABLE void save();
    // Into the main window; a matrix already there takes this one's window.
    Q_INVOKABLE void dock();
    // The window's close button: parks it. The profile's own matrix docks
    // instead while the main window has no matrix.
    Q_INVOKABLE void close();
    // From the Matrices list: opens a parked matrix's window again, or
    // brings a floating one to the front.
    Q_INVOKABLE void open();
    // Takes an extra matrix out of the profile, asking first while it has
    // cameras. The profile's own matrix stays.
    Q_INVOKABLE void remove();
    Q_INVOKABLE void answerRemove(bool remove);
    // Onto the first empty tile, or a new one.
    Q_INVOKABLE void addCamera(const QString& cameraId);
    // The window QML made for this matrix: it is placed, shown and followed
    // from here.
    Q_INVOKABLE void attachWindow(QWindow* window);

    const ProfileMatrixRecord& record() const { return m_record; }
    void setRecord(const ProfileMatrixRecord& record);
    QWindow* window() const { return m_window; }
    void setActive(bool active);
    void setFloating(bool floating);
    void setParked(bool parked);
    // Shows, hides and places the window as the record says.
    void applyPlace();

  signals:
    void placeChanged();
    void nameChanged();
    void layoutChanged();
    void dirtyChanged();
    void activeChanged();
    void menusChanged();
    void removeAskedChanged();

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    void rememberPlace();

    MatrixWindows* m_owner;
    TileLayoutModel* m_layout;
    ProfileMatrixRecord m_record;
    bool m_main;
    bool m_active = false;
    bool m_templateMenuOpen = false;
    bool m_cameraMenuOpen = false;
    bool m_removeAsked = false;
    QPointer<QWindow> m_window;
    QTimer m_placeTimer;
};

// Cameras opened in a window of their own. They follow the timeline like the
// tiles, and are neither saved nor reopened.
class CameraWindowList : public QAbstractListModel {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

  public:
    enum Roles { WindowIdRole = Qt::UserRole + 1, CameraIdRole, CameraNameRole, RestreamUrlRole,
                 RecordingRole, TitleRole };
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void add(const QVariantMap& camera);
    Q_INVOKABLE void close(int windowId);
    void closeOldest();

  signals:
    void countChanged();

  private:
    struct Row {
        int id;
        QVariantMap camera;
    };
    QList<Row> m_rows;
    int m_nextId = 1;
};

// The matrices of the loaded profile and the floating windows: the profile's
// own matrix is always the first row; extra matrices float. At most four
// windows float at once, matrices and cameras together, and they share the
// stream budget and the one timeline, whose bar stays in the main window.
class MatrixWindows : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(Matrices)
    QML_SINGLETON
    // The matrix in the main window, or null while every matrix floats.
    Q_PROPERTY(MatrixEntry* attached READ attached NOTIFY attachedChanged)
    Q_PROPERTY(MatrixEntry* mainMatrix READ mainMatrix CONSTANT)
    // What the main window says while every matrix floats.
    Q_PROPERTY(QString note READ note NOTIFY attachedChanged)
    Q_PROPERTY(int windowCount READ windowCount NOTIFY windowsChanged)
    Q_PROPERTY(bool canOpenWindow READ canOpenWindow NOTIFY windowsChanged)
    Q_PROPERTY(CameraWindowList* cameraWindows READ cameraWindows CONSTANT)
    Q_PROPERTY(bool dirty READ dirty NOTIFY dirtyChanged)
    // Switching profiles or quitting waits for Save, Don't save or Cancel
    // while the profile is unsaved.
    Q_PROPERTY(bool leaveAsked READ leaveAsked NOTIFY leaveAskedChanged)
    Q_PROPERTY(QString leaveQuestion READ leaveQuestion NOTIFY leaveAskedChanged)
    // The Live toolbar's Matrices list.
    Q_PROPERTY(bool listOpen READ listOpen WRITE setListOpen NOTIFY listOpenChanged)

  public:
    static MatrixWindows* create(QQmlEngine*, QJSEngine*) { return QmlInstance<MatrixWindows>::get(); }

    static constexpr int kMaxWindows = 4;
    enum Roles { MatrixRole = Qt::UserRole + 1, MatrixIdRole };

    MatrixWindows(AppDatabase* db, TileLayoutModel* main, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setCommands(CommandRegistry* commands);
    void setToasts(ToastHub* toasts);
    // The active site's cameras, for Add camera.
    void setCameras(QAbstractItemModel* cameras) { m_cameras = cameras; }
    QAbstractItemModel* cameras() const { return m_cameras; }

    MatrixEntry* attached() const;
    MatrixEntry* mainMatrix() const { return m_entries.first(); }
    MatrixEntry* entry(const QString& matrixId) const;
    void park(MatrixEntry* entry);
    void reopen(MatrixEntry* entry);
    QString note() const;
    int windowCount() const;
    bool canOpenWindow() const { return windowCount() < kMaxWindows; }
    CameraWindowList* cameraWindows() const { return m_cameraWindows; }
    bool dirty() const;
    // The floating matrix whose window has the focus, else null.
    MatrixEntry* focusedFloating() const;
    // What the tile keys and Remove matrix act on: the focused floating
    // matrix, else the one in the main window.
    MatrixEntry* activeMatrix() const;
    bool leaveAsked() const { return bool(m_leave); }
    bool listOpen() const { return m_listOpen; }
    void setListOpen(bool open);
    // A row of the Matrices list: closes the list and opens the matrix.
    Q_INVOKABLE void openFromList(MatrixEntry* entry);
    QString leaveQuestion() const { return m_leaveQuestion; }

    // Runs then at once, or, while the profile is unsaved, after Save or
    // Don't save; Cancel drops it. question says what then does.
    void leaveProfile(const QString& question, std::function<void()> then,
                      std::function<void()> cancelled = {});
    // "save" or "discard" saves or reverts the profile and goes on; anything
    // else stays.
    Q_INVOKABLE void answerLeave(const QString& answer);
    // True when the app may quit now; otherwise it asks first and quits
    // after Save or Don't save.
    bool requestQuit();

    // A new matrix of the profile, empty on a 2x2 grid, in its own window.
    Q_INVOKABLE QString newMatrix();
    // A camera in its own window; params as MatrixViewModel::fullScreenParams.
    Q_INVOKABLE void openCamera(const QVariantMap& params);
    void setFloating(MatrixEntry* entry, bool floating);
    void removeMatrix(MatrixEntry* entry);
    void saveAll();
    void revertAll();
    void persist(MatrixEntry* entry);
    void toast(const QString& message) const;
    QString limitText() const;

  signals:
    void attachedChanged();
    void windowsChanged();
    void dirtyChanged();
    void leaveAskedChanged();
    void listOpenChanged();

  private:
    void rebuild();
    void updateFocus();
    void syncCommands();
    void onCommand(const QString& id);

    AppDatabase* m_db;
    QPointer<TileLayoutModel> m_main;
    QPointer<CommandRegistry> m_commands;
    QPointer<ToastHub> m_toasts;
    QPointer<QAbstractItemModel> m_cameras;
    QList<MatrixEntry*> m_entries;
    CameraWindowList* m_cameraWindows;
    std::function<void()> m_leave;
    std::function<void()> m_leaveCancelled;
    QString m_leaveQuestion;
    bool m_listOpen = false;
};
