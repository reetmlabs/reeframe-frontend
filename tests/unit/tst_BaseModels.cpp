// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "RoleTableModel.h"
#include "Sparkline.h"
#include "TreeListModel.h"
#include <QAbstractItemModelTester>
#include <QStandardItemModel>
#include <QTest>

// The C++ behind the base controls: Sparkline's points, the table's
// columns and sorting, the tree's check boxes.
class TestBaseModels : public QObject {
    Q_OBJECT

    static QStandardItemModel* cameras(QObject* parent) {
        auto* model = new QStandardItemModel(parent);
        model->setItemRoleNames({{Qt::UserRole + 1, "name"}, {Qt::UserRole + 2, "bitrate"}});
        const QList<std::pair<QString, int>> rows{
            {"Camera 10", 2000}, {"camera 9", 4000}, {"Lobby", 1000}};
        for (const auto& [name, bitrate] : rows) {
            auto* item = new QStandardItem;
            item->setData(name, Qt::UserRole + 1);
            item->setData(bitrate, Qt::UserRole + 2);
            model->appendRow(item);
        }
        return model;
    }

    static QStringList column(const RoleTableModel& table, int c) {
        QStringList out;
        for (int r = 0; r < table.rowCount(); ++r)
            out << table.index(r, c).data().toString();
        return out;
    }

  private slots:
    void sparklinePointsSpanTheBox() {
        const auto points = Sparkline::points({0, 5, 10}, QSizeF(100, 20), qQNaN(), qQNaN(), 0);
        QCOMPARE(points.size(), 3);
        QCOMPARE(points.at(0), QPointF(0, 20));
        QCOMPARE(points.at(1), QPointF(50, 10));
        QCOMPARE(points.at(2), QPointF(100, 0));
        // A fixed range, and a flat line in the middle.
        QCOMPARE(Sparkline::points({50}, QSizeF(100, 20), 0, 100, 0).first(), QPointF(50, 10));
        QCOMPARE(Sparkline::points({3, 3}, QSizeF(100, 20), qQNaN(), qQNaN(), 0).at(1).y(), 10.0);
        QVERIFY(Sparkline::points({}, QSizeF(100, 20), 0, 1, 0).isEmpty());
    }

    void tableColumnsComeFromRoles() {
        RoleTableModel table;
        QAbstractItemModelTester tester(&table);
        table.setSource(cameras(&table));
        table.setColumnSpecs({QVariantMap{{"role", "name"}, {"title", "Name"}, {"width", 100}},
                              QVariantMap{{"role", "bitrate"}, {"title", "Bitrate"}, {"width", 80}}});
        QCOMPARE(table.columnCount(), 2);
        QCOMPARE(table.rowCount(), 3);
        QCOMPARE(table.title(1), QStringLiteral("Bitrate"));
        QCOMPARE(column(table, 0), (QStringList{"Camera 10", "camera 9", "Lobby"}));
        // The last column takes the rest; widths follow the scale.
        QCOMPARE(table.columnWidth(1, 400), 300.0);
        table.setUnitScale(1.5);
        QCOMPARE(table.columnWidth(0, 400), 150.0);
    }

    void headerClicksSortUpDownThenBack() {
        RoleTableModel table;
        table.setSource(cameras(&table));
        table.setColumns({"name", "bitrate"});
        table.toggleSort(0);
        // Numbers in names sort as numbers, case aside.
        QCOMPARE(column(table, 0), (QStringList{"camera 9", "Camera 10", "Lobby"}));
        QCOMPARE(table.sourceRow(0), 1);
        table.toggleSort(0);
        QCOMPARE(column(table, 0), (QStringList{"Lobby", "Camera 10", "camera 9"}));
        table.toggleSort(0);
        QCOMPARE(table.sortColumnIndex(), -1);
        QCOMPARE(column(table, 0), (QStringList{"Camera 10", "camera 9", "Lobby"}));
        table.toggleSort(1);
        QCOMPARE(column(table, 1), (QStringList{"1000", "2000", "4000"}));
    }

    void checkingAParentChecksItsChildren() {
        TreeListModel tree;
        QAbstractItemModelTester tester(&tree);
        tree.setItems({QVariantMap{
            {"id", "hq"}, {"text", "HQ"}, {"checkable", true},
            {"children", QVariantList{
                QVariantMap{{"id", "lobby"}, {"text", "Lobby"}, {"checkable", true}},
                QVariantMap{{"id", "gate"}, {"text", "Gate"}, {"checkable", true}}}}}});
        const QModelIndex hq = tree.indexOfId("hq");
        const QModelIndex gate = tree.indexOfId("gate");
        QCOMPARE(tree.rowCount(hq), 2);
        QCOMPARE(tree.parent(gate), hq);
        tree.toggle(gate);
        QCOMPARE(hq.data(TreeListModel::CheckStateRole).toInt(), int(Qt::PartiallyChecked));
        QCOMPARE(hq.data(TreeListModel::CheckTextRole).toString(), QStringLiteral("partly checked"));
        QCOMPARE(tree.checkedIds(), QStringList{"gate"});
        tree.toggle(hq);
        QCOMPARE(hq.data(TreeListModel::CheckStateRole).toInt(), int(Qt::Checked));
        QCOMPARE(tree.checkedIds(), (QStringList{"lobby", "gate"}));
        tree.toggle(hq);
        QVERIFY(tree.checkedIds().isEmpty());
    }
};

QTEST_MAIN(TestBaseModels)
#include "tst_BaseModels.moc"
