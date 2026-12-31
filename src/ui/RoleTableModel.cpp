// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RoleTableModel.h"

// The list model turned into columns, before sorting.
class RoleTableModel::Columns : public QAbstractTableModel {
  public:
    using QAbstractTableModel::QAbstractTableModel;

    void setSource(QAbstractItemModel* source) {
        beginResetModel();
        if (m_source)
            disconnect(m_source, nullptr, this, nullptr);
        m_source = source;
        if (source) {
            const auto reset = [this] {
                beginResetModel();
                endResetModel();
            };
            connect(source, &QAbstractItemModel::modelReset, this, reset);
            connect(source, &QAbstractItemModel::layoutChanged, this, reset);
            connect(source, &QAbstractItemModel::rowsAboutToBeInserted, this,
                    [this](const QModelIndex&, int first, int last) { beginInsertRows({}, first, last); });
            connect(source, &QAbstractItemModel::rowsInserted, this, [this] { endInsertRows(); });
            connect(source, &QAbstractItemModel::rowsAboutToBeRemoved, this,
                    [this](const QModelIndex&, int first, int last) { beginRemoveRows({}, first, last); });
            connect(source, &QAbstractItemModel::rowsRemoved, this, [this] { endRemoveRows(); });
            connect(source, &QAbstractItemModel::dataChanged, this,
                    [this](const QModelIndex& from, const QModelIndex& to) {
                        if (columnCount() > 0)
                            emit dataChanged(index(from.row(), 0), index(to.row(), columnCount() - 1));
                    });
        }
        mapRoles();
        endResetModel();
    }
    void setColumns(const QStringList& columns, const QStringList& tones = {}) {
        beginResetModel();
        m_names = columns;
        m_toneNames = tones;
        mapRoles();
        endResetModel();
    }
    int roleOf(int column) const { return m_roles.value(column, -1); }

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.isValid() || !m_source ? 0 : m_source->rowCount();
    }
    int columnCount(const QModelIndex& parent = {}) const override {
        return parent.isValid() ? 0 : int(m_names.size());
    }
    QVariant data(const QModelIndex& index, int role) const override {
        if (!m_source || !index.isValid())
            return {};
        if (role == ColumnRole)
            return m_names.value(index.column());
        if (role == SourceRowRole)
            return index.row();
        if (role == ToneRole) {
            const int tone = m_toneRoles.value(index.column(), -1);
            return tone < 0 ? QVariant(QString()) : m_source->index(index.row(), 0).data(tone);
        }
        if (role != Qt::DisplayRole)
            return {};
        return m_source->index(index.row(), 0).data(roleOf(index.column()));
    }

  private:
    void mapRoles() {
        m_roles.clear();
        m_toneRoles.clear();
        const QHash<int, QByteArray> names = m_source ? m_source->roleNames() : QHash<int, QByteArray>{};
        for (const QString& column : m_names)
            m_roles.append(names.key(column.toUtf8(), -1));
        for (int c = 0; c < m_names.size(); ++c) {
            const QString tone = m_toneNames.value(c);
            m_toneRoles.append(tone.isEmpty() ? -1 : names.key(tone.toUtf8(), -1));
        }
    }

    QPointer<QAbstractItemModel> m_source;
    QStringList m_names;
    QStringList m_toneNames;
    QList<int> m_roles;
    QList<int> m_toneRoles;
};

RoleTableModel::RoleTableModel(QObject* parent)
    : QSortFilterProxyModel(parent), m_table(new Columns(this)) {
    setSourceModel(m_table);
    setDynamicSortFilter(true);
}

void RoleTableModel::setSource(QAbstractItemModel* source) {
    if (m_source == source)
        return;
    m_source = source;
    m_table->setSource(source);
    emit sourceChanged();
}

void RoleTableModel::setColumns(const QStringList& columns) {
    if (m_columns == columns)
        return;
    m_columns = columns;
    m_table->setColumns(columns, m_tones);
    m_sortColumn = -1;
    sort(-1);
    emit columnsChanged();
    emit sortChanged();
}

void RoleTableModel::setColumnSpecs(const QVariantList& specs) {
    if (m_specs == specs)
        return;
    m_specs = specs;
    QStringList roles;
    QStringList tones;
    for (const QVariant& spec : specs) {
        roles << spec.toMap().value(QStringLiteral("role")).toString();
        tones << spec.toMap().value(QStringLiteral("toneRole")).toString();
    }
    m_tones = tones;
    setColumns(roles);
    emit columnsChanged();
}

void RoleTableModel::setUnitScale(qreal scale) {
    if (qFuzzyCompare(m_scale, scale))
        return;
    m_scale = scale;
    emit columnsChanged();
}

qreal RoleTableModel::columnWidth(int column, qreal viewWidth) const {
    const auto widthOf = [this](int c) {
        return m_specs.value(c).toMap().value(QStringLiteral("width"), 120).toReal() * m_scale;
    };
    const qreal own = widthOf(column);
    if (column != m_specs.size() - 1)
        return own;
    qreal used = 0;
    for (int c = 0; c < column; ++c)
        used += widthOf(c);
    return qMax(own, viewWidth - used);
}

QString RoleTableModel::title(int column) const {
    const QVariantMap spec = m_specs.value(column).toMap();
    return spec.value(QStringLiteral("title"), m_columns.value(column)).toString();
}

void RoleTableModel::toggleSort(int column) {
    if (column < 0 || column >= m_columns.size())
        return;
    if (m_sortColumn != column) {
        m_sortColumn = column;
        m_ascending = true;
    } else if (m_ascending) {
        m_ascending = false;
    } else {
        m_sortColumn = -1;
        m_ascending = true;
    }
    sort(m_sortColumn, m_ascending ? Qt::AscendingOrder : Qt::DescendingOrder);
    emit sortChanged();
}

int RoleTableModel::sourceRow(int row) const {
    return mapToSource(index(row, 0)).row();
}

void RoleTableModel::clickRow(QItemSelectionModel* selection, int row, int modifiers) {
    if (!selection || row < 0 || row >= rowCount())
        return;
    const QModelIndex at = index(row, 0);
    const auto rows = QItemSelectionModel::Rows;
    if ((modifiers & Qt::ShiftModifier) && m_anchor >= 0 && m_anchor < rowCount()) {
        const QItemSelection range(index(qMin(m_anchor, row), 0),
                                   index(qMax(m_anchor, row), columnCount() - 1));
        selection->select(range, QItemSelectionModel::ClearAndSelect | rows);
        selection->setCurrentIndex(at, QItemSelectionModel::NoUpdate);
        return;
    }
    m_anchor = row;
    if (modifiers & Qt::ControlModifier)
        selection->setCurrentIndex(at, QItemSelectionModel::Toggle | rows);
    else
        selection->setCurrentIndex(at, QItemSelectionModel::ClearAndSelect | rows);
}

void RoleTableModel::moveTo(QItemSelectionModel* selection, int row, int modifiers) {
    if (!selection || row < 0 || row >= rowCount())
        return;
    if (modifiers & Qt::ShiftModifier)
        clickRow(selection, row, Qt::ShiftModifier);
    else
        clickRow(selection, row, Qt::NoModifier);
}

QList<int> RoleTableModel::sourceRows(const QModelIndexList& indexes) const {
    QList<int> rows;
    for (const QModelIndex& index : indexes) {
        const int row = mapToSource(index).row();
        if (row >= 0 && !rows.contains(row))
            rows << row;
    }
    return rows;
}

QHash<int, QByteArray> RoleTableModel::roleNames() const {
    return {{Qt::DisplayRole, "display"}, {ColumnRole, "column"}, {SourceRowRole, "sourceRow"},
            {ToneRole, "tone"}};
}

QVariant RoleTableModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
        return m_columns.value(section);
    // A header delegate's "column" comes from this role; Qt 6.8 prefers it to
    // the cell's own column, so an empty answer put column 0 in every cell.
    if (orientation == Qt::Horizontal && role == ColumnRole)
        return section;
    return QSortFilterProxyModel::headerData(section, orientation, role);
}

namespace {

// "Camera 10" after "Camera 9", as people read, and case aside. Digit runs
// compare as numbers. QCollator's numeric mode does this only outside the C
// locale, which is what services and CI run in.
int naturalCompare(const QString& a, const QString& b) {
    qsizetype i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (a.at(i).isDigit() && b.at(j).isDigit()) {
            const qsizetype si = i, sj = j;
            while (i < a.size() && a.at(i).isDigit())
                ++i;
            while (j < b.size() && b.at(j).isDigit())
                ++j;
            QStringView x = QStringView(a).sliced(si, i - si);
            QStringView y = QStringView(b).sliced(sj, j - sj);
            while (x.size() > 1 && x.front() == u'0')
                x = x.sliced(1);
            while (y.size() > 1 && y.front() == u'0')
                y = y.sliced(1);
            if (x.size() != y.size())
                return x.size() < y.size() ? -1 : 1;
            if (const int c = x.compare(y))
                return c;
            continue;
        }
        const QChar ca = a.at(i).toCaseFolded();
        const QChar cb = b.at(j).toCaseFolded();
        if (ca != cb)
            return ca < cb ? -1 : 1;
        ++i;
        ++j;
    }
    if (i < a.size() || j < b.size())
        return i < a.size() ? 1 : -1;
    return 0;
}

} // namespace

bool RoleTableModel::lessThan(const QModelIndex& left, const QModelIndex& right) const {
    const QVariant a = left.data();
    const QVariant b = right.data();
    if (a.typeId() == QMetaType::QString || b.typeId() == QMetaType::QString)
        return naturalCompare(a.toString(), b.toString()) < 0;
    return QVariant::compare(a, b) == QPartialOrdering::Less;
}
