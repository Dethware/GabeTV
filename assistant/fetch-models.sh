#!/bin/bash
# Download what the assistant runs on, once: sherpa-onnx (the library), the speech
# recognition models and GLaDOS's voice. About 600 MB, into build/downloads/, unpacked into
# build/sherpa-onnx/ and build/models/. Nothing of it goes into the repository.
#
# Usage: ./fetch-models.sh
set -euo pipefail
HERE=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
RELEASES=https://github.com/k2-fsa/sherpa-onnx/releases/download
DOWNLOADS=$HERE/build/downloads

# fetch <release/file> <sha256>: into DOWNLOADS, unless it is there already.
fetch() {
    local file=$DOWNLOADS/${1##*/}
    if ! echo "$2  $file" | sha256sum --check --status 2>/dev/null; then
        echo "downloading ${1##*/}"
        curl --fail --location --progress-bar --output "$file.part" "$RELEASES/$1"
        echo "$2  $file.part" | sha256sum --check --quiet
        mv "$file.part" "$file"
    fi
}

# unpack <file> <folder> <member...>: these members of the archive's one folder, into folder.
unpack() {
    local archive=$DOWNLOADS/$1 folder=$HERE/build/$2 top=${1%.tar.bz2}
    shift 2
    rm -rf "$folder"
    mkdir -p "$folder"
    tar --extract --file "$archive" --directory "$folder" --strip-components=1 "${@/#/$top/}"
}

mkdir -p "$DOWNLOADS"
fetch v2.0.4/sherpa-onnx-v2.0.4-linux-x64-shared.tar.bz2 \
    941e4d2617bd6cc7a57c0b5db13d1066cecaf1972c500e885bbfd754d441f4d0
fetch asr-models/sherpa-onnx-nemo-parakeet-tdt-0.6b-ultra-int8.tar.bz2 \
    d216b71d7f628b3f2f2a20ee7ead39ff0b075984959eb4bf6ddf8dc8da737c09
fetch asr-models/silero_vad.onnx \
    9e2449e1087496d8d4caba907f23e0bd3f78d91fa552479bb9c23ac09cbb1fd6
fetch tts-models/vits-piper-en_US-glados.tar.bz2 \
    fa2b82a4984468081db8cebbaa7c0b1e008492ac2b4276d7f628d6141b6a2d1c
fetch tts-models/lexicon-en-us.txt \
    8b67ae549a465eee78f92ecb74644ad90c3c58ce65f19c68baf85878a10ef73a

unpack sherpa-onnx-v2.0.4-linux-x64-shared.tar.bz2 sherpa-onnx include lib
unpack sherpa-onnx-nemo-parakeet-tdt-0.6b-ultra-int8.tar.bz2 models/parakeet \
    encoder.int8.onnx decoder.int8.onnx joiner.int8.onnx tokens.txt
unpack vits-piper-en_US-glados.tar.bz2 models/glados en_US-glados.onnx tokens.txt
cp "$DOWNLOADS/silero_vad.onnx" "$HERE/build/models/"
cp "$DOWNLOADS/lexicon-en-us.txt" "$HERE/build/models/glados/"
