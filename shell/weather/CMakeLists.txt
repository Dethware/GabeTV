# TvShell.Weather: see ../DEVELOPMENT.md.

qt_add_library(tvshell_weather STATIC)

file(GLOB weather_icons RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS icons/*.svg)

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
