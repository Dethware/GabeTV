# music: the TV's music player, playing from Navidrome with libmpv. See DEVELOPMENT.md.

cmake_minimum_required(VERSION 3.21)

project(music
    VERSION 0.1.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pinned to what SteamOS 3.10.1 ships (see toolchains/steamos-3.10).
find_package(Qt6 6.12 REQUIRED COMPONENTS DBus Gui Network Quick QuickShapes)
find_package(SDL3 3.4 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
# From SteamOS's own mpv package, in the build image (Dockerfile); bundled in lib/ (build.sh).
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)

qt_standard_project_setup(REQUIRES 6.12)

set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared shared)

qt_add_executable(music
    main.cpp
)

# The colours and sizes, one object for every file.
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(music
    URI Music
    QML_FILES
        ActionMenu.qml
        AlbumPage.qml
        ArtistPage.qml
        CoverArt.qml
        CoverTile.qml
        Format.js
        HoldOk.qml
        LibraryPage.qml
        Main.qml
        NowPlayingPage.qml
        PlainButton.qml
        PlayerBar.qml
        PlayerIcon.qml
        RoundButton.qml
        Shelf.qml
        TabButton.qml
        Theme.qml
    SOURCES
        navidrome/AlbumView.cpp
        navidrome/AlbumView.h
        navidrome/ItemModel.cpp
        navidrome/ItemModel.h
        navidrome/Library.cpp
        navidrome/Library.h
        navidrome/NavidromeClient.cpp
        navidrome/NavidromeClient.h
        navidrome/NavidromeConfig.cpp
        navidrome/NavidromeConfig.h
        player/Lyrics.cpp
        player/Lyrics.h
        player/Mpris.cpp
        player/Mpris.h
        player/Player.cpp
        player/Player.h
    DEPENDENCIES
        QtQuick
        QtCore
        TARGET tvshared_app
        TARGET tvshared_input
)

# The generated type registration includes the headers by name.
target_include_directories(music PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/navidrome
    ${CMAKE_CURRENT_SOURCE_DIR}/player
)

target_link_libraries(music
    PRIVATE
        Qt6::DBus
        Qt6::Gui
        Qt6::Network
        Qt6::Quick
        Qt6::QuickShapes
        PkgConfig::MPV
        tvshared_app
        tvshared_appplugin
        tvshared_input
        tvshared_inputplugin
)
