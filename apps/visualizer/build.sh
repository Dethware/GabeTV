#!/bin/bash
# Build the visualizer in the SteamOS toolchain image (toolchains/steamos-3.10): libprojectM
# at a pinned commit first, then the program. Output: build/visualizer/, the program with
# libprojectM in lib/ next to it (./deploy.sh copies it over).
#
# Usage: ./build.sh [cmake build options for the program...]
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd -- "$HERE/../.." && pwd)
IMAGE=${IMAGE:-tv/toolchains/steamos-3.10:dev}
BUILD_TYPE=${BUILD_TYPE:-RelWithDebInfo}
# libprojectM: a commit of https://github.com/projectM-visualizer/projectm. 4.2.0 before its
# release, for projectm_opengl_render_frame_fbo (drawing into our framebuffer).
PROJECTM_COMMIT=${PROJECTM_COMMIT:-9e26f5b5bf89b015f197a16a61bcb21f4946d985}

# Fetching is the one step with network access; the builds run without.
SRC=$HERE/build/projectm-src
if [ ! -d "$SRC/.git" ]; then
    git init --quiet "$SRC"
    git -C "$SRC" fetch --quiet --depth 1 https://github.com/projectM-visualizer/projectm.git "$PROJECTM_COMMIT"
    git -C "$SRC" checkout --quiet FETCH_HEAD
    git -C "$SRC" submodule --quiet update --init --depth 1
elif [ "$(git -C "$SRC" rev-parse HEAD)" != "$PROJECTM_COMMIT" ]; then
    echo "build/projectm-src is not at $PROJECTM_COMMIT: remove it to fetch that commit" >&2
    exit 1
fi

run() {
    docker run --rm --network none -u "$(id -u):$(id -g)" "$@"
}

# libprojectM, a shared library (LGPL), without its playlist: the program chooses presets
# itself. The source is mounted writable: projectm-eval generates its parser into it.
run -v "$SRC:/projectm" -v "$HERE/build:/out" "$IMAGE" sh -euc "
    cmake -S /projectm -B /out/projectm-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/out/projectm -DCMAKE_INSTALL_LIBDIR=lib \
        -DENABLE_PLAYLIST=OFF -DENABLE_SYSTEM_PROJECTM_EVAL=OFF -DBUILD_TESTING=OFF >/dev/null
    cmake --build /out/projectm-build
    cmake --install /out/projectm-build >/dev/null
"

# The program. The whole repository is mounted: it uses ../../shared.
run -v "$REPO:/src:ro" -v "$HERE/build:/out" "$IMAGE" sh -euc "
    cmake -S /src/apps/visualizer -B /out/program -G Ninja -DCMAKE_BUILD_TYPE=$BUILD_TYPE \
        -DCMAKE_PREFIX_PATH=/out/projectm >/dev/null
    cmake --build /out/program $*
"

# The folder that goes to the Steam Machine.
rm -rf "$HERE/build/visualizer"
mkdir -p "$HERE/build/visualizer/lib"
cp "$HERE/build/program/visualizer" "$HERE/build/visualizer/"
cp -P "$HERE"/build/projectm/lib/libprojectM-4.so.4* "$HERE/build/visualizer/lib/"
echo "built build/visualizer/"
