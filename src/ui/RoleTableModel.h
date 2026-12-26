// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QAbstractTableModel>
#include <QItemSelectionModel>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

// Shows a list model (one row per item, values in roles) as a table for
// UiTable: one column per role in columns, sortable by any of them. The
// cell's value is in the "display" role; the column's role name in
// "column" and the source row in "sourceRow", for delegates and actions.
class RoleTableModel : public QSortFilterProxyModel {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QAbstractItemModel* source READ source WRITE setSource NOTIFY sourceChanged)
    // Role names, one per column, in order.
    Q_PROPERTY(QStringList columns READ columns WRITE setColumns NOTIFY columnsChanged)
    // Or the columns with their titles and widths: [{role, title, width}].
    Q_PROPERTY(QVariantList columnSpecs READ columnSpecs WRITE setColumnSpecs NOTIFY columnsChanged)
    // The interface scale the widths are multiplied by.
    Q_PROPERTY(qreal unitScale READ unitScale WRITE setUnitScale NOTIFY columnsChanged)
    // The column sorted by, -1 for the source's order.
    Q_PROPERTY(int sortColumn READ sortColumnIndex NOTIFY sortChanged)
    Q_PROPERTY(bool ascending READ ascending NOTIFY sortChanged)

  public:
    enum Roles { ColumnRole = Qt::UserRole + 1, SourceRowRole, ToneRole };

    explicit RoleTableModel(QObject* parent = nullptr);

    QAbstractItemModel* source() const { return m_source; }
    void setSource(QAbstractItemModel* source);
    QStringList columns() const { return m_columns; }
    void setColumns(const QStringList& columns);
    QVariantList columnSpecs() const { return m_specs; }
    void setColumnSpecs(const QVariantList& specs);
    qreal unitScale() const { return m_scale; }
    void setUnitScale(qreal scale);

    // A column's width in a view of viewWidth: its own width times the
    // scale; the last column also takes what is left.
    Q_INVOKABLE qreal columnWidth(int column, qreal viewWidth) const;
    Q_INVOKABLE QString title(int column) const;
    int sortColumnIndex() const { return m_sortColumn; }
    bool ascending() const { return m_ascending; }

    // A header click: sorts by that column, then the other way, then back
    // to the source's order.
    Q_INVOKABLE void toggleSort(int column);
    Q_INVOKABLE int sourceRow(int row) const;
    // A click on a row: alone it selects only that row, with Ctrl it adds
    // or removes it, with Shift it selects from the last clicked row.
    Q_INVOKABLE void clickRow(QItemSelectionModel* selection, int row, int modifiers);
    // Up / Down moved the current row to row: it becomes the selection,
    // or with Shift extends it.
    Q_INVOKABLE void moveTo(QItemSelectionModel* selection, int row, int modifiers);
    // The source rows of selected indexes, each once, in table order.
    Q_INVOKABLE QList<int> sourceRows(const QModelIndexList& indexes) const;

    QHash<int, QByteArray> roleNames() const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;

  signals:
    void sourceChanged();
    void columnsChanged();
    void sortChanged();

  protected:
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;

  private:
    class Columns;
    Columns* m_table;
    QPointer<QAbstractItemModel> m_source;
    QStringList m_columns;
    QStringList m_tones;
    QVariantList m_specs;
    qreal m_scale = 1;
    int m_sortColumn = -1;
    int m_anchor = -1;
    bool m_ascending = true;
};
