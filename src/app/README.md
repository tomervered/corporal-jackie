# app — Entry point

- `PlayerApplication`: everything but the window: the database, preferences, the Session and how it is wired to the torrent transport, the source adapters, the browse model, the library and the caches. Tested in `tests/tst_app` and `tests/tst_ui`.
- `Preferences`, `Caches`: what Settings shows for torrent storage and the two caches.
- `Downloads`: saving a video to the download folder (the `downloads` QML object): torrents in order through the stream broker or the normal way through `TorrentDownloader`, web links with Qt's network stack, sharing per download. Tested in `tests/tst_downloads`.
- `FilePicker`: the system's file and folder dialogs (the `FilePicker` QML type), through Qt's platform code; Qt Quick Dialogs is not used.
- `FileList`: an Android TV has no file window, so there a `FilePicker` shows this list of drives, folders and files (`FileListPopup.qml`), made for the remote. Files of other apps need Android's "All files access", asked for from the list only.
- `KeyedListModel`: the `KeyedList` QML type. Poster lists and rows update in place through it, so a list that loads more keeps the posters it has.
- `main.cpp`: logging and crash reports, the mpv target, the QML window, and the `--smoke-test` CI check (which also fails on any QML warning).
