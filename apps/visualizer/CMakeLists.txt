# visualizer: music visualizer for the TV, drawing with libprojectM. See DEVELOPMENT.md.

cmake_minimum_required(VERSION 3.21)

project(visualizer
    VERSION 0.1.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pinned to what SteamOS 3.10.1 ships (see toolchains/steamos-3.10).
find_package(Qt6 6.12 REQUIRED COMPONENTS DBus Gui OpenGL Quick)
find_package(SDL3 3.4 REQUIRED CONFIG)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET libpulse)
# Built by build.sh at a pinned commit, found through CMAKE_PREFIX_PATH.
find_package(projectM4 4.2 REQUIRED)

qt_standard_project_setup(REQUIRES 6.12)

set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../shared shared)

qt_add_executable(visualizer
    main.cpp
)

qt_add_qml_module(visualizer
    URI Visualizer
    QML_FILES
        Browser.qml
        Main.qml
    SOURCES
        PresetCheck.cpp
        PresetCheck.h
        PresetLibrary.cpp
        PresetLibrary.h
        ProjectMSupport.cpp
        ProjectMSupport.h
        SoundCapture.cpp
        SoundCapture.h
        TrackWatcher.cpp
        TrackWatcher.h
        VisualizerView.cpp
        VisualizerView.h
    DEPENDENCIES
        QtQuick
        TARGET tvshared_app
        TARGET tvshared_input
)

# The generated type registration includes the headers by name.
target_include_directories(visualizer PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(visualizer
    PRIVATE
        Qt6::DBus
        Qt6::Gui
        Qt6::OpenGL
        Qt6::Quick
        PkgConfig::PULSE
        libprojectM::projectM
        tvshared_app
        tvshared_appplugin
        tvshared_input
        tvshared_inputplugin
)

# libprojectM goes in lib/ next to the program (build.sh, deploy.sh).
set_target_properties(visualizer PROPERTIES
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN/lib"
)
