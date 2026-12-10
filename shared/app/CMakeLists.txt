# TvShared.App: a program's side of being shown by the shell. See ../DEVELOPMENT.md.

find_package(PkgConfig REQUIRED)
pkg_check_modules(TVSHARED_XCB REQUIRED IMPORTED_TARGET xcb)

qt_add_library(tvshared_app STATIC)

qt_add_qml_module(tvshared_app
    URI TvShared.App
    SOURCES
        OnScreen.cpp
        OnScreen.h
        ShellClient.cpp
        ShellClient.h
    DEPENDENCIES
        # QWindow, the type of their window property.
        QtQuick
)

# Plain C++, not for QML.
target_sources(tvshared_app PRIVATE QuitOnTermination.cpp QuitOnTermination.h ScaleToScreen.cpp ScaleToScreen.h)

# The generated type registration includes the headers by name.
target_include_directories(tvshared_app PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(tvshared_app
    PUBLIC
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        PkgConfig::TVSHARED_XCB
)
