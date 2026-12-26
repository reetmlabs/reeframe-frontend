// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "Sparkline.h"
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

Sparkline::Sparkline(QQuickItem* parent) : QQuickPaintedItem(parent) {
    setAntialiasing(true);
}

void Sparkline::setValues(const QList<qreal>& values) {
    if (m_values == values)
        return;
    m_values = values;
    emit valuesChanged();
    update();
}

void Sparkline::setColor(const QColor& color) {
    if (m_color == color)
        return;
    m_color = color;
    emit styleChanged();
    update();
}

void Sparkline::setFillColor(const QColor& color) {
    if (m_fill == color)
        return;
    m_fill = color;
    emit styleChanged();
    update();
}

void Sparkline::setLineWidth(qreal width) {
    if (qFuzzyCompare(m_lineWidth, width))
        return;
    m_lineWidth = width;
    emit styleChanged();
    update();
}

void Sparkline::setMinimum(qreal minimum) {
    m_min = minimum;
    emit valuesChanged();
    update();
}

void Sparkline::setMaximum(qreal maximum) {
    m_max = maximum;
    emit valuesChanged();
    update();
}

QList<QPointF> Sparkline::points(const QList<qreal>& values, const QSizeF& size, qreal minimum,
                                 qreal maximum, qreal inset) {
    QList<QPointF> result;
    if (values.isEmpty() || size.isEmpty())
        return result;
    const auto [lo, hi] = std::minmax_element(values.begin(), values.end());
    const qreal low = std::isnan(minimum) ? *lo : minimum;
    const qreal high = std::isnan(maximum) ? *hi : maximum;
    const qreal width = size.width() - 2 * inset;
    const qreal height = size.height() - 2 * inset;
    const qreal step = values.size() > 1 ? width / (values.size() - 1) : 0;
    for (int i = 0; i < values.size(); ++i) {
        const qreal share = high > low ? (std::clamp(values.at(i), low, high) - low) / (high - low) : 0.5;
        const qreal x = values.size() > 1 ? inset + i * step : inset + width / 2;
        result.append(QPointF(x, inset + (1 - share) * height));
    }
    return result;
}

void Sparkline::paint(QPainter* painter) {
    const QList<QPointF> line = points(m_values, size(), m_min, m_max, m_lineWidth);
    if (line.isEmpty())
        return;
    QPainterPath path(line.first());
    for (int i = 1; i < line.size(); ++i)
        path.lineTo(line.at(i));
    if (m_fill.alpha() > 0 && line.size() > 1) {
        QPainterPath area = path;
        area.lineTo(line.last().x(), height());
        area.lineTo(line.first().x(), height());
        area.closeSubpath();
        painter->fillPath(area, m_fill);
    }
    painter->setPen(QPen(m_color, m_lineWidth, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (line.size() == 1)
        painter->drawPoint(line.first());
    else
        painter->drawPath(path);
}
