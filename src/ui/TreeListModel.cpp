// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "TreeListModel.h"
#include <functional>

TreeListModel::TreeListModel(QObject* parent)
    : QAbstractItemModel(parent), m_root(std::make_unique<Node>()) {}

TreeListModel::~TreeListModel() = default;

void TreeListModel::setItems(const QVariantList& items) {
    beginResetModel();
    m_items = items;
    m_root = std::make_unique<Node>();
    build(m_root.get(), items);
    endResetModel();
    emit itemsChanged();
    emit checkedChanged();
}

void TreeListModel::build(Node* parent, const QVariantList& items) {
    for (const QVariant& value : items) {
        const QVariantMap map = value.toMap();
        auto node = std::make_unique<Node>();
        node->id = map.value(QStringLiteral("id")).toString();
        node->text = map.value(QStringLiteral("text")).toString();
        node->icon = map.value(QStringLiteral("icon")).toString();
        node->checkable = map.value(QStringLiteral("checkable")).toBool();
        node->checked = map.value(QStringLiteral("checked")).toBool();
        node->parent = parent;
        build(node.get(), map.value(QStringLiteral("children")).toList());
        parent->children.push_back(std::move(node));
    }
}

TreeListModel::Node* TreeListModel::node(const QModelIndex& index) const {
    return index.isValid() ? static_cast<Node*>(index.internalPointer()) : m_root.get();
}

QModelIndex TreeListModel::indexOf(Node* n) const {
    if (!n || n == m_root.get())
        return {};
    const auto& siblings = n->parent->children;
    for (int row = 0; row < int(siblings.size()); ++row)
        if (siblings[row].get() == n)
            return createIndex(row, 0, n);
    return {};
}

QModelIndex TreeListModel::index(int row, int column, const QModelIndex& parent) const {
    Node* p = node(parent);
    if (column != 0 || row < 0 || row >= int(p->children.size()))
        return {};
    return createIndex(row, 0, p->children[row].get());
}

QModelIndex TreeListModel::parent(const QModelIndex& child) const {
    if (!child.isValid())
        return {};
    return indexOf(node(child)->parent);
}

int TreeListModel::rowCount(const QModelIndex& parent) const {
    return parent.column() > 0 ? 0 : int(node(parent)->children.size());
}

int TreeListModel::columnCount(const QModelIndex&) const { return 1; }

Qt::CheckState TreeListModel::stateOf(const Node* n) const {
    if (n->children.empty())
        return n->checked ? Qt::Checked : Qt::Unchecked;
    int checked = 0, partly = 0, checkable = 0;
    for (const auto& child : n->children) {
        if (!child->checkable)
            continue;
        ++checkable;
        const Qt::CheckState s = stateOf(child.get());
        checked += s == Qt::Checked;
        partly += s == Qt::PartiallyChecked;
    }
    if (checkable == 0)
        return n->checked ? Qt::Checked : Qt::Unchecked;
    if (checked == checkable)
        return Qt::Checked;
    return checked + partly > 0 ? Qt::PartiallyChecked : Qt::Unchecked;
}

QVariant TreeListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid())
        return {};
    const Node* n = node(index);
    switch (role) {
    case Qt::DisplayRole: return n->text;
    case IdRole: return n->id;
    case IconRole: return n->icon;
    case CheckableRole: return n->checkable;
    case CheckStateRole: return int(stateOf(n));
    case CheckTextRole: {
        // For screen readers.
        if (!n->checkable)
            return QString();
        const Qt::CheckState s = stateOf(n);
        return s == Qt::Checked ? tr("checked")
             : s == Qt::PartiallyChecked ? tr("partly checked") : tr("not checked");
    }
    default: return {};
    }
}

QHash<int, QByteArray> TreeListModel::roleNames() const {
    return {{Qt::DisplayRole, "display"}, {IdRole, "itemId"}, {IconRole, "iconName"},
            {CheckableRole, "checkable"}, {CheckStateRole, "checkState"},
            {CheckTextRole, "checkText"}};
}

void TreeListModel::setCheckedBelow(Node* n, bool checked) {
    n->checked = checked;
    for (auto& child : n->children)
        if (child->checkable)
            setCheckedBelow(child.get(), checked);
}

void TreeListModel::emitUp(Node* n) {
    // The item, everything under it, and its parents change state.
    std::function<void(Node*)> down = [&](Node* m) {
        const QModelIndex i = indexOf(m);
        emit dataChanged(i, i, {CheckStateRole, CheckTextRole});
        for (auto& child : m->children)
            down(child.get());
    };
    down(n);
    for (Node* p = n->parent; p && p != m_root.get(); p = p->parent) {
        const QModelIndex i = indexOf(p);
        emit dataChanged(i, i, {CheckStateRole, CheckTextRole});
    }
}

void TreeListModel::setChecked(const QModelIndex& index, bool checked) {
    Node* n = node(index);
    if (!index.isValid() || !n->checkable)
        return;
    setCheckedBelow(n, checked);
    emitUp(n);
    emit checkedChanged();
}

void TreeListModel::toggle(const QModelIndex& index) {
    if (index.isValid())
        setChecked(index, stateOf(node(index)) != Qt::Checked);
}

QModelIndex TreeListModel::indexOfId(const QString& id) const {
    std::function<Node*(Node*)> find = [&](Node* n) -> Node* {
        for (auto& child : n->children) {
            if (child->id == id)
                return child.get();
            if (Node* found = find(child.get()))
                return found;
        }
        return nullptr;
    };
    return indexOf(find(m_root.get()));
}

QStringList TreeListModel::checkedIds() const {
    QStringList ids;
    std::function<void(const Node*)> walk = [&](const Node* n) {
        for (const auto& child : n->children) {
            if (child->children.empty() && child->checkable && child->checked)
                ids << child->id;
            walk(child.get());
        }
    };
    walk(m_root.get());
    return ids;
}
