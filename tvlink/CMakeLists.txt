cmake_minimum_required(VERSION 3.21)

project(tvlink
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Pinned to what SteamOS 3.10.1 ships (see toolchains/steamos-3.10).
find_package(Qt6 6.12 REQUIRED COMPONENTS Core DBus Network WebSockets)

qt_standard_project_setup(REQUIRES 6.12)

qt_add_executable(tvlink
    src/main.cpp
    src/Client.cpp
    src/Client.h
    src/Registration.h
    src/Ssap.cpp
    src/Ssap.h
    src/ButtonSocket.cpp
    src/ButtonSocket.h
    src/TvService.cpp
    src/TvService.h
    src/WakeOnLan.cpp
    src/WakeOnLan.h
)

target_link_libraries(tvlink
    PRIVATE
        Qt6::Core
        Qt6::DBus
        Qt6::Network
        Qt6::WebSockets
)
