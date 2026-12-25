// SPDX-FileCopyrightText: 2026 Reeframe contributors
// SPDX-License-Identifier: Apache-2.0

#include "SiteBadgeEditViewModel.h"

#include "SiteFacts.h"
#include "SiteManager.h"

#include <QRegularExpression>

SiteBadgeEditViewModel::SiteBadgeEditViewModel(SiteFacts* facts, SiteManager* sites,
                                               QObject* parent)
    : QObject(parent), m_facts(facts), m_sites(sites) {}

QString SiteBadgeEditViewModel::siteName() const {
    return m_sites && isOpen() ? m_sites->siteName(m_siteId) : QString();
}

void SiteBadgeEditViewModel::open(const QString& siteId) {
    if (!m_facts)
        return;
    m_siteId = siteId;
    m_code = m_facts->shortCode(siteId);
    m_color = m_facts->color(siteId);
    m_default = false;
    emit openChanged();
    emit draftChanged();
}

void SiteBadgeEditViewModel::close() {
    if (m_siteId.isEmpty())
        return;
    m_siteId.clear();
    emit openChanged();
    emit draftChanged();
}

void SiteBadgeEditViewModel::setCode(const QString& code) {
    const QString clean = code.trimmed().toUpper();
    if (clean == m_code)
        return;
    m_code = clean;
    m_default = false;
    emit draftChanged();
}

void SiteBadgeEditViewModel::setColor(const QColor& color) {
    if (color == m_color)
        return;
    m_color = color;
    m_default = false;
    emit draftChanged();
}

QString SiteBadgeEditViewModel::errorText() const {
    if (!isOpen() || m_default)
        return {};
    static const QRegularExpression valid(QStringLiteral("^[A-Z0-9]{2,3}$"));
    if (!valid.match(m_code).hasMatch())
        return tr("Use 2 or 3 letters or digits");
    if (m_facts && m_facts->codeTaken(m_code, m_siteId))
        return tr("Another site uses %1").arg(m_code);
    return {};
}

QVariantList SiteBadgeEditViewModel::swatches() const {
    static const char* const names[] = {"Violet", "Cyan", "Sand", "Pink", "Slate", "White"};
    QVariantList out;
    const QList<QColor> hues = SiteFacts::palette();
    for (int i = 0; i < hues.size(); ++i)
        out.append(QVariantMap{{QStringLiteral("color"), hues.at(i)},
                               {QStringLiteral("name"), tr(names[i])},
                               {QStringLiteral("selected"), hues.at(i) == m_color}});
    return out;
}

void SiteBadgeEditViewModel::useDefault() {
    if (!m_facts || !isOpen())
        return;
    m_code = m_facts->defaultShortCode(m_siteId);
    m_color = m_facts->defaultColor(m_siteId);
    m_default = true;
    emit draftChanged();
}

void SiteBadgeEditViewModel::save() {
    if (!canSave())
        return;
    if (m_default) {
        m_facts->setShortCode(m_siteId, {});
        m_facts->setColor(m_siteId, {});
    } else {
        m_facts->setShortCode(m_siteId, m_code == m_facts->defaultShortCode(m_siteId) ? QString() : m_code);
        m_facts->setColor(m_siteId, m_color == m_facts->defaultColor(m_siteId) ? QColor() : m_color);
    }
    close();
}
