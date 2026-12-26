#!/bin/bash
# Build OpenTitus for gabecube with Zig (static SDL3 and miniaudio, targeting glibc 2.27,
# so no toolchain container is needed). Output: build/opentitus/ (./deploy.sh copies it over).
#
# Usage: ./build.sh
#        VERSION=v0.9.3 ./build.sh
#        SRC=/path/to/OpenTitus ./build.sh   # build from a local checkout
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
# Pinned release tag of https://github.com/peterix/OpenTitus.
VERSION=${VERSION:-v0.9.3}
DEFAULT_SRC=$HERE/build/src
SRC=${SRC:-$DEFAULT_SRC}

command -v zig >/dev/null 2>&1 || { echo "zig (0.16.0) is required on PATH" >&2; exit 1; }

if [ "$SRC" = "$DEFAULT_SRC" ]; then
    if [ ! -d "$SRC/.git" ]; then
        git clone --quiet --depth 1 --branch "$VERSION" \
            https://github.com/peterix/OpenTitus.git "$SRC"
    elif [ "$(git -C "$SRC" describe --tags --exact-match 2>/dev/null || true)" != "$VERSION" ]; then
        echo "build/src is not at $VERSION: remove it to fetch that version" >&2
        exit 1
    fi
    BUILD_VERSION=$VERSION
else
    BUILD_VERSION=$(git -C "$SRC" describe --tags --always --dirty 2>/dev/null || echo "$VERSION")
fi

rm -rf "$HERE/build/opentitus"
mkdir -p "$HERE/build/opentitus"

(
    cd "$SRC"
    zig build --release=small \
        -Dtarget=x86_64-linux-gnu.2.27 \
        -Dcpu=baseline \
        -Dversion="$BUILD_VERSION" \
        --prefix "$HERE/build/opentitus"
)

# Keep only the binary and VERSION in the build output; game data stays out of it.
rm -rf "$HERE/build/opentitus/TITUS" "$HERE/build/opentitus/MOKTAR"
echo "$BUILD_VERSION" > "$HERE/build/opentitus/VERSION"
du -sh "$HERE/build/opentitus"
