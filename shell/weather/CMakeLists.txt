# TvShell.Weather: see ../DEVELOPMENT.md.

qt_add_library(tvshell_weather STATIC)

# yr's icons stay as they came (icons/README.md). The shell's dark background gets a copy
# with the snowflakes in the light clouds' grey instead of light blue, which from across the
# room looked like the darker blue raindrops. A light theme would use the originals.
file(GLOB weather_icon_sources CONFIGURE_DEPENDS icons/*.svg)
set(weather_icons)
foreach(source IN LISTS weather_icon_sources)
    get_filename_component(name ${source} NAME)
    set(icon ${CMAKE_CURRENT_BINARY_DIR}/icons-dark/${name})
    file(READ ${source} svg)
    string(REPLACE "fill=\"#47c0e3\"" "fill=\"#dddddd\"" svg "${svg}")
    # Rewritten only when it changed, so the resources aren't rebuilt at every configure.
    file(WRITE ${icon}.new "${svg}")
    file(COPY_FILE ${icon}.new ${icon} ONLY_IF_DIFFERENT)
    file(REMOVE ${icon}.new)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
    set_source_files_properties(${icon} PROPERTIES QT_RESOURCE_ALIAS icons/${name})
    list(APPEND weather_icons ${icon})
endforeach()

qt_add_qml_module(tvshell_weather
    URI TvShell.Weather
    QML_FILES
        CloudPanel.qml
        ForecastGraph.qml
        GraphGrid.qml
        GraphPanel.qml
        HumidityPanel.qml
        PrecipitationPanel.qml
        TemperaturePanel.qml
        WeatherIcon.qml
        WeatherNow.qml
        WeatherPlace.qml
        WindPanel.qml
    SOURCES
        WeatherForecast.cpp
        WeatherForecast.h
    RESOURCES
        ${weather_icons}
    DEPENDENCIES
        TARGET tvshell_common
)

# The generated type registration includes the headers by name.
target_include_directories(tvshell_weather PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_link_libraries(tvshell_weather
    PUBLIC
        Qt6::Network
        Qt6::Qml
        Qt6::Quick
        tvshell_common
)
