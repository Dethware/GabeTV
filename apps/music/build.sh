#!/bin/bash
# Build the music player in its build image (Dockerfile): against SteamOS's own Qt, with
# libmpv and the few libraries SteamOS lacks next to it. Output: build/music/ (./deploy.sh
# copies it over).
#
# Usage: ./build.sh [cmake build options...]
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
REPO=$(cd -- "$HERE/../.." && pwd)
IMAGE=${IMAGE:-tv/apps/music:dev}
BUILD_TYPE=${BUILD_TYPE:-RelWithDebInfo}
# Packages mpv needs that SteamOS 3.10 doesn't install; their libraries go into lib/.
# ./deploy.sh checks on the Steam Machine that nothing else is missing.
BUNDLED_PACKAGES="mpv mujs libcdio libcdio-paranoia libsixel libxpresent uchardet openal"

docker image inspect "$IMAGE" >/dev/null 2>&1 || docker build -t "$IMAGE" "$HERE"

mkdir -p "$HERE/build/program"
rm -rf "$HERE/build/music"
mkdir -p "$HERE/build/music"
# The whole repository is mounted: the program uses ../../shared. The program looks for
# libraries in lib/ next to it first. RPATH, not RUNPATH (--force-rpath): it also applies to
# what libmpv itself loads.
docker run --rm --network none -u "$(id -u):$(id -g)" -e HOME=/tmp \
    -v "$REPO:/src:ro" -v "$HERE/build/program:/out" -v "$HERE/build/music:/folder" "$IMAGE" \
    sh -euc "
        cmake -S /src/apps/music -B /out -G Ninja -DCMAKE_BUILD_TYPE=$BUILD_TYPE \
            -DCMAKE_SKIP_RPATH=ON >/dev/null
        cmake --build /out $*
        install -m755 /out/music /folder/music
        patchelf --force-rpath --set-rpath '\$ORIGIN/lib' /folder/music
        mkdir /folder/lib
        pacman -Qlq $BUNDLED_PACKAGES | grep -E '^/usr/lib/[^/]+\.so(\.[0-9]+)*\$' | xargs cp -a -t /folder/lib
        pacman -Q $BUNDLED_PACKAGES > /folder/lib/PACKAGES
        # libmpv names this one by its full path, which no search path can redirect.
        patchelf --replace-needed /usr/lib/libmujs.so libmujs.so /folder/lib/libmpv.so.2.*
    "
du -sh "$HERE/build/music"
