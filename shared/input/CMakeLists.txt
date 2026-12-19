# TvShared.Input: the controller as keys, keys that arrive fresh, and the hold-OK gesture.
# See ../DEVELOPMENT.md.

qt_add_library(tvshared_input STATIC)

qt_add_qml_module(tvshared_input
    URI TvShared.Input
    QML_FILES
        HoldOk.qml
    SOURCES
        GamepadInput.cpp
        GamepadInput.h
        FreshKeys.cpp
        FreshKeys.h
        SpatialNav.cpp
        SpatialNav.h
    DEPENDENCIES
        # QWindow, the type of their window property.
        QtQuick
)

# The generated type registration includes the headers by name.
target_include_directories(tvshared_input PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(tvshared_input
    PUBLIC
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        SDL3::SDL3
)
