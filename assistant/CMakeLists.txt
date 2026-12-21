cmake_minimum_required(VERSION 3.21)

project(assistant
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The prebuilt sherpa-onnx that fetch-models.sh unpacks: include/ and lib/.
set(SHERPA_ONNX_DIR "" CACHE PATH "The unpacked sherpa-onnx release")

# Pinned to what SteamOS 3.10.1 ships (see toolchains/steamos-3.10).
find_package(Qt6 6.12 REQUIRED COMPONENTS Core DBus)

qt_standard_project_setup(REQUIRES 6.12)

# Only the C interface: the C++ one is built with GCC's old std::string, which Qt isn't.
add_library(sherpa-onnx SHARED IMPORTED)
set_target_properties(sherpa-onnx PROPERTIES
    IMPORTED_LOCATION "${SHERPA_ONNX_DIR}/lib/libsherpa-onnx-c-api.so"
    INTERFACE_INCLUDE_DIRECTORIES "${SHERPA_ONNX_DIR}/include"
)

qt_add_executable(assistant
    src/main.cpp
    src/Answerer.h
    src/AssistantService.cpp
    src/AssistantService.h
    src/Client.cpp
    src/Client.h
    src/Engine.cpp
    src/Engine.h
    src/OpenRequest.cpp
    src/OpenRequest.h
    src/Player.cpp
    src/Player.h
    src/Recognizer.cpp
    src/Recognizer.h
    src/Recordings.cpp
    src/Recordings.h
    src/SoundDip.cpp
    src/SoundDip.h
    src/TurnEnd.cpp
    src/TurnEnd.h
    src/Utterance.h
    src/Voice.cpp
    src/Voice.h
    src/Wav.cpp
    src/Wav.h
    src/Words.cpp
    src/Words.h
)

target_link_libraries(assistant
    PRIVATE
        Qt6::Core
        Qt6::DBus
        sherpa-onnx
)

# The libraries and the models are deployed next to the program. RPATH, not RUNPATH, so that
# it also applies to what libsherpa-onnx loads.
target_link_options(assistant PRIVATE -Wl,--disable-new-dtags "-Wl,-rpath-link,${SHERPA_ONNX_DIR}/lib")
set_target_properties(assistant PROPERTIES
    BUILD_RPATH "$ORIGIN/lib"
    BUILD_WITH_INSTALL_RPATH OFF
)
