# TvShell.Apps: see ../DEVELOPMENT.md.

qt_add_library(tvshell_apps STATIC)

qt_add_qml_module(tvshell_apps
    URI TvShell.Apps
    QML_FILES
        HomePlace.qml
        AppTile.qml
    SOURCES
        AppRegistry.cpp
        AppRegistry.h
        AppSettings.cpp
        AppSettings.h
        ManagedApp.cpp
        ManagedApp.h
    DEPENDENCIES
        TARGET tvshared_input
        TARGET tvshared_ui
        TARGET tvshell_common
        TARGET tvshell_switch
)

# The generated type registration includes the headers by name.
target_include_directories(tvshell_apps PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(tvshell_apps
    PUBLIC
        Qt6::DBus
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        PkgConfig::XCB
        tvshared_input
        tvshared_ui
        tvshell_common
        tvshell_switch
)
