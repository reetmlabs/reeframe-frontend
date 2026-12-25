// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SettingsViewModel.h"
#include "OverlayPrefs.h"

#include <QRegularExpression>

namespace {

// The draft properties, named the same here and on OverlayPrefs.
constexpr const char* kDraftFields[] = {
    "slotTl",   "slotTc",   "slotTr",   "slotBl",    "slotBc",          "slotBr",
    "customTl", "customTc", "customTr", "customBl",  "customBc",        "customBr",
    "fontSize", "textColor", "bgOpacity", "headerShowClose", "headerShowExpand",
    "siteBadge"};

} // namespace

SettingsViewModel::SettingsViewModel(QObject* parent) : QObject(parent) {}

void SettingsViewModel::setPrefs(OverlayPrefs* prefs) {
    if (m_prefs == prefs)
        return;
    m_prefs = prefs;
    emit prefsChanged();
    reset();
}

void SettingsViewModel::setTextColor(const QString& color) {
    static const QRegularExpression hex(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    if (hex.match(color).hasMatch())
        m_textColor = color;
    emit textColorChanged();
}

QVariantList SettingsViewModel::siteBadgeOptions() const {
    return {QVariantMap{{"value", "auto"}, {"label", tr("Auto, when the layout mixes sites")}},
            QVariantMap{{"value", "always"}, {"label", tr("Always")}},
            QVariantMap{{"value", "never"}, {"label", tr("Never")}}};
}

void SettingsViewModel::apply() {
    if (!m_prefs)
        return;
    for (const char* field : kDraftFields)
        m_prefs->setProperty(field, property(field));
}

void SettingsViewModel::reset() {
    if (!m_prefs)
        return;
    for (const char* field : kDraftFields)
        setProperty(field, m_prefs->property(field));
}
