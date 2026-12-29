#include "AddonStore.h"

#include "Assign.h"
#include "Logging.h"

#include <algorithm>

namespace cj {

AddonStore::AddonStore(QObject* parent)
    : QObject(parent), m_directory(QString::fromLatin1(kDirectory))
{
}

void AddonStore::setDirectory(const QUrl& url)
{
    m_directory = url;
    m_all.clear();
    m_age.invalidate();
}

void AddonStore::setInstalled(const QSet<QString>& ids)
{
    if (assign(m_installed, ids) && !m_all.isEmpty())
        emit changed();
}

void AddonStore::open()
{
    if (!m_loading && (m_all.isEmpty() || !m_age.isValid() || m_age.elapsed() > kKeepMs))
        reload();
}

void AddonStore::reload()
{
    if (m_loading)
        return;
    m_loading = true;
    m_error.clear();
    emit changed();
    m_fetcher.get(m_directory, [this](const QJsonObject& json, const QString& error) {
        m_loading = false;
        m_error = error;
        if (error.isEmpty()) {
            m_all = stremio::parseAddonDirectory(json);
            m_age.start();
            qCInfo(lcSources) << "Add-on store:" << m_all.size() << "add-ons";
        }
        emit changed();
    });
}

void AddonStore::setSearch(const QString& text)
{
    if (assign(m_search, text))
        emit changed();
}

void AddonStore::setKind(const QString& kind)
{
    if (assign(m_kind, kind))
        emit changed();
}

bool AddonStore::shown(const stremio::Manifest& m) const
{
    if (!m_kind.isEmpty()
        && std::none_of(m.resources.begin(), m.resources.end(), [this](const stremio::Resource& r) { return r.name == m_kind; }))
        return false;
    // Every word typed, in the name or the description.
    const QStringList words = m_search.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return std::all_of(words.begin(), words.end(), [&m](const QString& w) {
        return m.name.contains(w, Qt::CaseInsensitive) || m.description.contains(w, Qt::CaseInsensitive);
    });
}

QVariantList AddonStore::entries() const
{
    QVariantList out;
    for (const stremio::StoreEntry& e : m_all) {
        const stremio::Manifest& m = e.manifest;
        if (!shown(m))
            continue;
        QStringList offers;
        for (const stremio::Resource& r : m.resources)
            if (!offers.contains(r.name))
                offers << r.name;
        out << QVariantMap{{"key", m.id},
                           {"name", m.name},
                           {"version", m.version},
                           {"description", m.description.simplified()},
                           {"logo", m.logo},
                           {"offers", offers},
                           {"torrents", m.p2p},
                           {"link", e.link.toString(QUrl::FullyEncoded)},
                           {"configureUrl", m.configurable ? stremio::configureUrl(e.link).toString(QUrl::FullyEncoded) : QString()},
                           {"setupFirst", m.configurationRequired},
                           {"installed", m_installed.contains(m.id)}};
    }
    return out;
}

} // namespace cj
