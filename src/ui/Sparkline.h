// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#pragma once
#include <QColor>
#include <QList>
#include <QPointF>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

// A small line of recent values, as on System health cards. Painted once
// per change, never animated. The range is the values' own unless minimum
// and maximum are set.
class Sparkline : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QList<qreal> values READ values WRITE setValues NOTIFY valuesChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    // Under the line, faint; transparent for none.
    Q_PROPERTY(QColor fillColor READ fillColor WRITE setFillColor NOTIFY styleChanged)
    Q_PROPERTY(qreal lineWidth READ lineWidth WRITE setLineWidth NOTIFY styleChanged)
    Q_PROPERTY(qreal minimum READ minimum WRITE setMinimum NOTIFY valuesChanged)
    Q_PROPERTY(qreal maximum READ maximum WRITE setMaximum NOTIFY valuesChanged)

  public:
    explicit Sparkline(QQuickItem* parent = nullptr);

    QList<qreal> values() const { return m_values; }
    void setValues(const QList<qreal>& values);
    QColor color() const { return m_color; }
    void setColor(const QColor& color);
    QColor fillColor() const { return m_fill; }
    void setFillColor(const QColor& color);
    qreal lineWidth() const { return m_lineWidth; }
    void setLineWidth(qreal width);
    qreal minimum() const { return m_min; }
    void setMinimum(qreal minimum);
    qreal maximum() const { return m_max; }
    void setMaximum(qreal maximum);

    // The line's points in a size x size box: x spread evenly, the highest
    // value at the top. A flat line sits in the middle.
    static QList<QPointF> points(const QList<qreal>& values, const QSizeF& size, qreal minimum,
                                 qreal maximum, qreal inset);

    void paint(QPainter* painter) override;

  signals:
    void valuesChanged();
    void styleChanged();

  private:
    QList<qreal> m_values;
    QColor m_color = Qt::gray;
    QColor m_fill = Qt::transparent;
    qreal m_lineWidth = 1.5;
    qreal m_min = qQNaN();
    qreal m_max = qQNaN();
};
