#pragma once
// The add-on store: a directory of community add-ons to look through and
// install from. A directory is an "addon_catalog" of the Stremio protocol
// (docs/protocol.md): one JSON answer with each add-on's link and manifest.
// It is asked for only when the person opens the store, and kept in memory
// for an hour. Searching and filtering happen here, on the list we have:
// nothing typed leaves the computer. Installing goes the usual way
// (CatalogBrowser::installAddon, after the consent question).

#include "JsonFetcher.h"
#include "StremioProtocol.h"

#include <QElapsedTimer>
#include <QSet>
#include <QVariantList>

namespace cj {

class AddonStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)   // as filtered, in the directory's order
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY changed)
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY changed)   // one of kinds, or "" for all
    Q_PROPERTY(QString host READ host CONSTANT)   // who is asked, for the page to say

public:
    static constexpr auto kDirectory = "https://v3-cinemeta.strem.io/addon_catalog/all/community.json";
    static constexpr qint64 kKeepMs = 60 * 60 * 1000;

    explicit AddonStore(QObject* parent = nullptr);

    // Another directory (tests).
    void setDirectory(const QUrl& url);
    // The ids installed now; their entries say so.
    void setInstalled(const QSet<QString>& ids);

    // Asks the directory, unless a fresh list is here or on its way.
    Q_INVOKABLE void open();
    Q_INVOKABLE void reload();

    QVariantList entries() const;
    int total() const { return int(m_all.size()); }
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }
    QString search() const { return m_search; }
    void setSearch(const QString& text);
    QString kind() const { return m_kind; }
    // "catalog" (lists), "meta" (details), "stream" or "subtitles".
    void setKind(const QString& kind);
    QString host() const { return m_directory.host(); }

signals:
    void changed();

private:
    bool shown(const stremio::Manifest& m) const;

    JsonFetcher m_fetcher;
    QUrl m_directory;
    QList<stremio::StoreEntry> m_all;
    QSet<QString> m_installed;
    QElapsedTimer m_age;   // since the list came
    bool m_loading = false;
    QString m_error;
    QString m_search;
    QString m_kind;
};

} // namespace cj
