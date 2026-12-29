# Source adapters: Stremio add-ons and local folders (Step 5), and the
# browse panel's model. Network access through Qt Network only.
add_library(cj_sources STATIC
    SourceTypes.h SourceAdapter.h Mailbox.h
    StremioProtocol.cpp StremioProtocol.h
    StremioEpg.cpp StremioEpg.h
    LiveGuide.cpp LiveGuide.h
    StreamRanking.cpp StreamRanking.h
    SubtitleLanguages.cpp SubtitleLanguages.h
    JsonFetcher.cpp JsonFetcher.h
    JspProtocol.cpp JspProtocol.h
    JspClient.cpp JspClient.h
    StremioAdapter.cpp StremioAdapter.h
    LocalNames.cpp LocalNames.h
    LocalLibrary.cpp LocalLibrary.h
    AddonStore.cpp AddonStore.h
    WikiMazeSearch.cpp WikiMazeSearch.h
    CatalogBrowser.cpp CatalogBrowser.h PlayFromCatalog.cpp
)
target_include_directories(cj_sources PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(cj_sources PUBLIC cj_common cj_session Qt6::Core Qt6::Network)
