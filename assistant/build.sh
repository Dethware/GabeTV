#!/bin/bash
# Build the voice assistant in the SteamOS toolchain image (toolchains/steamos-3.10).
# Output: assistant/build/program/ (./deploy.sh copies it over).
#
# Usage: ./fetch-models.sh                    first, once
#        ./build.sh [cmake build options...]
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
IMAGE=${IMAGE:-tv/toolchains/steamos-3.10:dev}
BUILD_TYPE=${BUILD_TYPE:-RelWithDebInfo}

[ -d "$HERE/build/sherpa-onnx" ] && [ -d "$HERE/build/models" ] || { echo "first: ./fetch-models.sh" >&2; exit 1; }

mkdir -p "$HERE/build/cmake" "$HERE/build/program/lib"
docker run --rm --network none -u "$(id -u):$(id -g)" \
    -v "$HERE:/src:ro" -v "$HERE/build/cmake:/out" "$IMAGE" \
    sh -c "cmake -S /src -B /out -G Ninja -DCMAKE_BUILD_TYPE=$BUILD_TYPE \
        -DSHERPA_ONNX_DIR=/src/build/sherpa-onnx >/dev/null && cmake --build /out $*"

install -m755 "$HERE/build/cmake/assistant" "$HERE/build/program/assistant"
install -m755 "$HERE"/build/sherpa-onnx/lib/lib{sherpa-onnx-c-api,onnxruntime}.so "$HERE/build/program/lib/"
