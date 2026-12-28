#pragma once
// What the browse panel binds to: catalogs from every source adapter, the
// items of one catalog, one item's details and episodes, and the ranked
// stream choices for one video. Playing a choice hands its PlayableSource to
// the PlaybackSession; the panel never sees an adapter or the player.
//
// Each list is a QVariantList of plain maps, small enough for a ListView.
// A newer request makes older answers stale: they are dropped when they
// arrive (rule 4), and every network request is bounded by a timeout.

#include "SourceAdapter.h"

#include <QHash>
#include <QObject>
#include <QVariantList>

#include <functional>
#include <QVariantMap>

namespace cj {

class AddonStore;
class LocalLibrary;
class PlaybackSession;
class StremioAdapter;
class WikiMazeSearch;

class CatalogBrowser : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList addons READ addons NOTIFY addonsChanged)
    Q_PROPERTY(bool installing READ installing NOTIFY addonsChanged)
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY foldersChanged)
    Q_PROPERTY(int localVideoCount READ localVideoCount NOTIFY foldersChanged)
    // The videos found in the folders and the download folder, for the Local page.
    Q_PROPERTY(QVariantList localVideos READ localVideos NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList catalogs READ catalogs NOTIFY catalogsChanged)
    Q_PROPERTY(int catalogIndex READ catalogIndex NOTIFY itemsChanged)
    Q_PROPERTY(QString search READ search NOTIFY itemsChanged)
    Q_PROPERTY(QStringList genres READ genres NOTIFY itemsChanged)
    Q_PROPERTY(QString genre READ genre NOTIFY itemsChanged)
    Q_PROPERTY(QStringList years READ years NOTIFY itemsChanged)
    Q_PROPERTY(QString year READ year NOTIFY itemsChanged)
    // WikiMaze's own search (filters, whole title store); see WikiMazeSearch.h.
    Q_PROPERTY(QObject* wikimaze READ wikimaze CONSTANT)
    // The add-ons to find and install; see AddonStore.h.
    Q_PROPERTY(QObject* store READ store CONSTANT)
    // A title's details shown in passing (Discover's preview): never moves
    // the details page. Empty until preview() is answered.
    Q_PROPERTY(QVariantMap previewDetail READ previewDetail NOTIFY previewChanged)
    // A trailer plays: at its end the page it was opened from comes back.
    Q_PROPERTY(bool trailerPlaying READ trailerPlaying NOTIFY trailerPlayingChanged)
    Q_PROPERTY(QVariantList homeRows READ homeRows NOTIFY homeChanged)
    Q_PROPERTY(QVariantList searchRows READ searchRows NOTIFY searchRowsChanged)
    Q_PROPERTY(QString searchAllText READ searchAllText NOTIFY searchRowsChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(bool itemsLoading READ itemsLoading NOTIFY itemsChanged)
    Q_PROPERTY(QString itemsError READ itemsError NOTIFY itemsChanged)
    Q_PROPERTY(bool canLoadMore READ canLoadMore NOTIFY itemsChanged)
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY detailChanged)
    Q_PROPERTY(QVariantList videos READ videos NOTIFY detailChanged)
    // An episode the details page should select once its list is there
    // (Continue Watching's next episode); "" for none. openPreview clears it.
    Q_PROPERTY(QString focusVideoId READ focusVideoId NOTIFY detailChanged)
    Q_PROPERTY(bool detailLoading READ detailLoading NOTIFY detailChanged)
    Q_PROPERTY(QString detailError READ detailError NOTIFY detailChanged)
    Q_PROPERTY(QString streamsTitle READ streamsTitle NOTIFY streamsChanged)
    Q_PROPERTY(QVariantList streams READ streams NOTIFY streamsChanged)
    Q_PROPERTY(bool streamsLoading READ streamsLoading NOTIFY streamsChanged)
    Q_PROPERTY(QStringList streamProblems READ streamProblems NOTIFY streamsChanged)
    // The series that is playing, for the episode list in the player. Empty
    // for a movie, a file or a link.
    Q_PROPERTY(QString playingShowName READ playingShowName NOTIFY playingShowChanged)
    Q_PROPERTY(QVariantList playingEpisodes READ playingEpisodes NOTIFY playingShowChanged)
    Q_PROPERTY(int playingEpisodeIndex READ playingEpisodeIndex NOTIFY playingShowChanged)

public:
    static constexpr int kHomeRows = 20;
    static constexpr int kRowItems = 30;

    explicit CatalogBrowser(PlaybackSession* session, QObject* parent = nullptr);

    // The adapters, in the order their catalogs and streams are listed.
    // v1 has the Stremio add-ons and local folders; a YouTube adapter is
    // added here later, nothing else changes.
    void addAdapter(SourceAdapter* adapter);
    void setStremio(StremioAdapter* stremio);
    void setLocal(LocalLibrary* local);

    QVariantList addons() const;
    QObject* wikimaze() const;
    QObject* store() const;
    QVariantMap previewDetail() const { return m_preview ? detailMap(*m_preview) : QVariantMap(); }
    bool trailerPlaying() const;
    bool installing() const { return m_installing > 0; }
    QStringList folders() const;
    bool scanning() const;
    int localVideoCount() const;
    QVariantList localVideos() const;
    // Plays one of localVideos (by its path), with the subtitles next to it.
    Q_INVOKABLE bool playLocal(const QString& path);
    // Asks the subtitle add-ons about the video that just started (as
    // play() does; Continue Watching too): `owner` is the item's adapter,
    // whose ids may be private.
    void fetchAddonSubtitles(const QString& owner, const QString& type, const QString& videoId);
    QVariantList catalogs() const;
    int catalogIndex() const { return m_catalogIndex; }
    QString search() const { return m_search; }
    QStringList genres() const { return m_catalogs.value(m_catalogIndex).genres; }
    QString genre() const { return m_genre; }
    QStringList years() const { return m_catalogs.value(m_catalogIndex).years; }
    QString year() const { return m_year; }
    QVariantList homeRows() const { return rowsMap(m_homeRows); }
    QVariantList searchRows() const { return rowsMap(m_searchRows); }
    QString searchAllText() const { return m_searchAllText; }
    QVariantList items() const;
    bool itemsLoading() const { return m_itemsLoading; }
    QString itemsError() const { return m_itemsError; }
    bool canLoadMore() const { return m_canLoadMore; }
    QVariantMap detail() const;
    // The item on the details page, as the add-on sent it (nullopt: none yet).
    const std::optional<MetaDetail>& currentDetail() const { return m_detail; }
    QVariantList videos() const;
    bool detailLoading() const { return m_detailLoading; }
    QString detailError() const { return m_detailError; }
    QString streamsTitle() const { return m_streamsTitle; }
    QVariantList streams() const;
    bool streamsLoading() const { return m_streamsLoading; }
    QStringList streamProblems() const { return m_streamProblems; }
    QString playingShowName() const { return m_playingShow ? m_playingShow->preview.name : QString(); }
    QVariantList playingEpisodes() const;
    int playingEpisodeIndex() const;
    // The series of the episode playing, as its add-on sent it (nullopt: none).
    const std::optional<MetaDetail>& playingShow() const { return m_playingShow; }
    QString focusVideoId() const { return m_focusVideoId; }
    void setFocusVideo(const QString& videoId)
    {
        m_focusVideoId = videoId;
        emit detailChanged();
    }

    Q_INVOKABLE void installAddon(const QString& link);
    Q_INVOKABLE void removeAddon(const QString& addonId);
    // Moves an add-on up (-1) or down (+1): its lists and streams come first.
    Q_INVOKABLE void moveAddon(const QString& addonId, int delta);
    // Off: the add-on stays installed but gives no lists, details or streams.
    Q_INVOKABLE void setAddonEnabled(const QString& addonId, bool enabled);
    // One list of an add-on off or on: off, it shows nowhere (Home, Discover, search).
    Q_INVOKABLE void setCatalogEnabled(const QString& addonId, const QString& type, const QString& catalogId, bool enabled);
    Q_INVOKABLE bool addFolder(const QUrl& folder);
    Q_INVOKABLE void removeFolder(const QString& path);

    // genre: one of the catalog's genres, or empty for none.
    Q_INVOKABLE void openCatalog(int index, const QString& search = {}, const QString& genre = {}, const QString& year = {});
    // The home page: the first page of every list that can be browsed.
    Q_INVOKABLE void loadHome();
    // Searches every list that can be searched (of one type, or all types
    // when empty); each answers into its own row.
    Q_INVOKABLE void searchAll(const QString& text, const QString& type = {});
    // An item of a home or search row: its details.
    Q_INVOKABLE void openRowItem(bool searchRow, int row, int index);
    // An item of the WikiMaze search row: its details.
    Q_INVOKABLE void openWikimazeItem(int index);
    // A series' details for the calendar: straight from its add-on, kept nowhere here.
    void fetchShow(const MetaPreview& item, SourceAdapter::MetaDone done);
    // Fetches the details of items[index] into previewDetail; -1 clears it.
    Q_INVOKABLE void preview(int index);
    // Plays the best trailer of the open item, or of the previewed one: a
    // video link in the player, a YouTube one by asking for its page.
    Q_INVOKABLE void playTrailer(bool ofPreview = false);
    Q_INVOKABLE void loadMore();
    Q_INVOKABLE void openItem(int index);
    // Shows an item that is not in the list: one from the library or history.
    void openPreview(const MetaPreview& item);
    // Shows an item whose details are already known (a Live TV channel).
    void showDetail(const MetaDetail& detail);
    // A video of the open item (an episode), or -1 for the item itself (a movie).
    Q_INVOKABLE void openVideo(int index);
    Q_INVOKABLE void play(int streamIndex);
    // An episode of the series that is playing: its streams, as openVideo
    // finds them for the open item.
    Q_INVOKABLE void openPlayingEpisode(int index);
    // Watch now on the next-episode card (or its countdown): the next
    // streams opened go on with the release playing now. When one with the
    // same add-on and binge group (Stremio's "bingeGroup" hint) turns up, it
    // plays; when none does, the list stays for the person to pick from.
    Q_INVOKABLE void followBinge();
    // Something started outside the browse panel (Continue Watching) is
    // this item's video: fetch its episodes for the player. Call after the
    // PlaybackSession has the new source.
    void setPlaying(const MetaPreview& item, const QString& videoId);

    // For tests and the app: the current state as plain types.
    QList<CatalogRef> catalogRefs() const { return m_catalogs; }
    QList<MetaPreview> itemList() const { return m_items; }
    QList<StreamOption> streamList() const { return m_streams; }
    // The film or episode whose streams are listed.
    QString streamsVideoId() const { return m_streamsVideoId; }
    // The subtitle languages the person ticked (codes from
    // SubtitleLanguages); add-on subtitles are ordered by them, and the first
    // ticked one is turned on. `first` says whether to do that at all
    // (Settings > Subtitles); without it, the add-ons' order, none turned on.
    void setSubtitleLanguages(std::function<QStringList()> ticked, std::function<bool()> first = {})
    {
        m_subtitleLanguages = std::move(ticked);
        m_subtitleLanguagesFirst = std::move(first);
    }
    // Where a finished download of a film or episode is ("" if none): its
    // streams then start with "On this computer", which plays that file.
    void setDownloadedFileLookup(std::function<QString(const QString& videoId)> lookup)
    {
        m_downloadedFile = std::move(lookup);
    }

signals:
    void addonsChanged();
    void foldersChanged();
    void catalogsChanged();
    void itemsChanged();
    void detailChanged();
    void streamsChanged();
    void homeChanged();
    void searchRowsChanged();
    void playingShowChanged();
    // Short messages for the panel: "Example installed", "Not an add-on link".
    void notice(const QString& text, bool isError);
    // An add-on to set up on its own page (in a browser) before installing.
    void addonSetupNeeded(const QString& name, const QString& page);
    void previewChanged();
    void trailerPlayingChanged();
    // A YouTube page to open in the browser, or in the YouTube app.
    void openPageRequested(const QString& page);
    // A choice is about to be handed to the PlaybackSession, then was.
    void aboutToPlay(const cj::PlayContext& context);
    void playStarted(const QString& title);

private:
    // One list on the home page or in search results.
    struct Row
    {
        int catalog = -1;   // index in m_catalogs
        QString name;
        QString type;
        QList<MetaPreview> items;
        bool loading = true;
        QString error;
    };
    static QVariantList rowsMap(const QList<Row>& rows);
    void fetchRows(QList<Row>* rows, quint64* gen, const QString& search, void (CatalogBrowser::*changed)());
    static void logHomeDone(const QList<Row>& rows, qint64 ms);
    void rebuildCatalogs();
    // Details from the cache, or from the item's adapter (then cached).
    void fetchDetail(const MetaPreview& item, SourceAdapter::MetaDone done);
    const MetaDetail* cachedDetail(const MetaPreview& item) const;
    static QVariantMap detailMap(const MetaDetail& detail);
    void fetchItems(bool append);
    SourceAdapter* adapterFor(const QString& id) const;
    QList<SourceAdapter*> adaptersAskedAbout(const QString& owner) const;

    PlaybackSession* m_session;
    QList<SourceAdapter*> m_adapters;
    StremioAdapter* m_stremio = nullptr;
    LocalLibrary* m_local = nullptr;
    int m_installing = 0;

    QList<CatalogRef> m_catalogs;
    int m_catalogIndex = -1;
    QString m_search;
    QString m_genre;
    QString m_year;
    bool m_homeLoaded = false;  // loadHome() ran: later list changes reload it
    QStringList m_homeKeys;     // the catalogs the home rows were loaded for
    QList<Row> m_homeRows;
    quint64 m_homeGen = 0;
    QList<Row> m_searchRows;
    QString m_searchAllText;
    QString m_searchType;
    WikiMazeSearch* m_wikimaze = nullptr;
    bool m_wikimazeRowsKept = true;   // the last search kept WikiMaze's own rows
    quint64 m_searchGen = 0;
    QList<MetaPreview> m_items;
    bool m_itemsLoading = false;
    QString m_itemsError;
    bool m_canLoadMore = false;
    quint64 m_itemsGen = 0;

    std::optional<MetaDetail> m_detail;
    // Details already fetched this run, by adapter, type and id: opening a
    // title again shows them at once (memory only, at most kMetaCacheSize).
    QHash<QString, MetaDetail> m_metaCache;
    bool m_detailLoading = false;
    QString m_detailError;
    quint64 m_detailGen = 0;
    std::optional<MetaDetail> m_preview;
    quint64 m_previewGen = 0;
    QUrl m_trailerUrl;   // the trailer last started
    AddonStore* m_store = nullptr;

    QString m_streamsTitle;
    QString m_streamsType;
    QString m_streamsVideoId;
    std::function<QString(const QString&)> m_downloadedFile;
    std::function<QStringList()> m_subtitleLanguages;
    std::function<bool()> m_subtitleLanguagesFirst;
    QString m_streamsAdapter;  // the adapter whose item the streams are for
    VideoEntry m_streamsVideo;
    QList<StreamOption> m_streams;
    bool m_streamsLoading = false;
    QStringList m_streamProblems;
    quint64 m_streamsGen = 0;

    // What play() last started, to keep the place when the user switches to
    // another source of the same video.
    QString m_playingVideoId;
    QUrl m_playingUrl;
    // The release a stream belongs to: who lists it, and its binge group.
    struct Release
    {
        QString provider;
        QString group;
    };
    Release m_playingRelease;
    std::optional<Release> m_followNext;   // asked by followBinge(), for the next openVideo()
    std::optional<Release> m_following;    // looked for in the streams coming in now
    void playFollowed();

    // The series of the video that plays, and where it plays from: another
    // source in the PlaybackSession clears it.
    std::optional<MetaDetail> m_playingShow;
    QString m_focusVideoId;
    QUrl m_playingShowUrl;
    quint64 m_playingGen = 0;
};

} // namespace cj
