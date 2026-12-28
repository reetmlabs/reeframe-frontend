// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QAbstractItemModel>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <memory>
#include <vector>

// A tree for UiTree, built from nested lists: each item a map with "id",
// "text", optional "icon", "checkable", "checked" and "children". Checking
// an item checks its children; a parent with some children checked shows
// partly checked.
class TreeListModel : public QAbstractItemModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList items READ items WRITE setItems NOTIFY itemsChanged)
    // The ids of checked items that have no children.
    Q_PROPERTY(QStringList checkedIds READ checkedIds NOTIFY checkedChanged)

  public:
    enum Roles { IdRole = Qt::UserRole + 1, IconRole, CheckableRole, CheckStateRole, CheckTextRole };
    Q_ENUM(Roles)

    explicit TreeListModel(QObject* parent = nullptr);
    ~TreeListModel() override;

    QVariantList items() const { return m_items; }
    void setItems(const QVariantList& items);
    QStringList checkedIds() const;

    // Checks or unchecks an item and everything under it.
    Q_INVOKABLE void setChecked(const QModelIndex& index, bool checked);
    Q_INVOKABLE void toggle(const QModelIndex& index);
    Q_INVOKABLE QModelIndex indexOfId(const QString& id) const;

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override;
    QModelIndex parent(const QModelIndex& child) const override;
    int rowCount(const QModelIndex& parent = {}) const override;
    int columnCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

  signals:
    void itemsChanged();
    void checkedChanged();

  private:
    struct Node {
        QString id, text, icon;
        bool checkable = false;
        bool checked = false;
        Node* parent = nullptr;
        std::vector<std::unique_ptr<Node>> children;
    };
    void build(Node* parent, const QVariantList& items);
    Node* node(const QModelIndex& index) const;
    QModelIndex indexOf(Node* node) const;
    Qt::CheckState stateOf(const Node* node) const;
    void setCheckedBelow(Node* node, bool checked);
    void emitUp(Node* node);

    QVariantList m_items;
    std::unique_ptr<Node> m_root;
};
