# The window and its parts, as one QML module (CorporalJackie). Used by the
# app and by tst_ui, which loads the same window against a fake player.
set(CJ_QML_FILES
    Main.qml Pages.qml SettingsPanel.qml PrivacyScreen.qml ContinueWatching.qml
    # settings
    SettingNote.qml SettingsGroup.qml SettingSwitch.qml
    SettingChoice.qml SettingActions.qml SettingRow.qml
    PictureSettings.qml TorrentPermissions.qml PrivacySettings.qml
    SubtitlePreview.qml SubtitleSettings.qml
    TorrentStorageSettings.qml DownloadSettings.qml
    # player
    ControlBar.qml SeekBar.qml PlayerCard.qml TracksCard.qml PlaybackSettingsCard.qml PictureCard.qml VolumeCard.qml
    SliderKnob.qml CardLine.qml CardNote.qml PlayerPanel.qml PanelRow.qml PlayerPill.qml PhonePlayer.qml
    CornerMask.qml PanelChoices.qml EpisodesPanel.qml LinkPopup.qml FileListPopup.qml Toast.qml UpNextCard.qml SubtitleLine.qml StatsOverlay.qml ShortcutsOverlay.qml CastDevices.qml CastOverlay.qml Format.js Notices.js
    # pages
    HomePage.qml SearchPage.qml DiscoverPage.qml DetailPage.qml StreamsPage.qml StreamList.qml
    LibraryPage.qml AddonsPage.qml AddonStoreList.qml CalendarPage.qml DiscoverPreview.qml FoldersPage.qml DownloadsPage.qml MorePage.qml LiveTvPage.qml
    # bare controls (Qt's templates, no ready-made style) and dialogs
    AbstractButton.qml ItemDelegate.qml Popup.qml Slider.qml ScrollBar.qml ScrollIndicator.qml
    Tip.qml AppMenu.qml AppMenuItem.qml ColorPicker.qml
    # pieces
    TileArt.qml TileGlow.qml ListCard.qml
    Theme.qml PlainText.qml Muted.qml Heading.qml PageTitle.qml SectionLabel.qml RowItem.qml
    RoundedArtwork.qml PosterTile.qml PosterRow.qml NavButton.qml NowPlayingCard.qml Chip.qml
    Icon.qml Icons.js IconButton.qml AppButton.qml AppField.qml AppCombo.qml AppSwitch.qml)
set(CJ_UI_RESOURCES images/logo.png images/subtitle-sample.jpg
    shaders/rounded-clip.frag.qsb shaders/poster-glow.frag.qsb)

# Adds the files to `target` as the CorporalJackie module, each served under
# its own name (not ../ui/).
function(cj_add_ui_module target)
    set(paths "")
    foreach(file IN LISTS CJ_QML_FILES)
        set(path "${CJ_UI_DIR}/${file}")
        set_source_files_properties(${path} PROPERTIES QT_RESOURCE_ALIAS ${file})
        list(APPEND paths ${path})
    endforeach()
    set(resources "")
    foreach(file IN LISTS CJ_UI_RESOURCES)
        set(path "${CJ_UI_DIR}/${file}")
        set_source_files_properties(${path} PROPERTIES QT_RESOURCE_ALIAS ${file})
        list(APPEND resources ${path})
    endforeach()
    set_source_files_properties(${CJ_UI_DIR}/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
    qt_add_qml_module(${target}
        URI CorporalJackie
        VERSION 1.0
        RESOURCE_PREFIX /
        QML_FILES ${paths}
        RESOURCES ${resources}
        OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/CorporalJackie"
    )
    # Byte code only, not a second copy of the screens as C++: 2.3 MB less in
    # the program, and no difference in start, scrolling or playback.
    set_target_properties(${target} PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")
endfunction()
set(CJ_UI_DIR "${CMAKE_CURRENT_LIST_DIR}")
