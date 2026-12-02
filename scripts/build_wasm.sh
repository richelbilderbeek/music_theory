#!/bin/bash
#
# Builds the WebAssembly version of MusicTheory,
# to be used by the 'Run' page of the website.
#
# Requires Emscripten (em++) to be installed and activated.
#
# Usage:
#
#   ./scripts/build_wasm.sh
#
# Output: docs/app/musictheory_wasm.js and docs/app/musictheory_wasm.wasm

set -e

if [[ "$PWD" =~ scripts$ ]]; then
    echo "FATAL ERROR."
    echo "Please run the script from the project root. "
    echo "Present working director: $PWD"
    echo " "
    echo "Tip: like this"
    echo " "
    echo "  ./scripts/build_wasm.sh"
    echo " "
    exit 42
fi

mkdir -p docs/app

# The music classes rely on <algorithm>, <cassert> and <iterator>
# being included transitively, which is not the case for Emscripten's libc++.
# wasm/trace.h replaces RibiClasses' trace.h
em++ \
  -std=c++17 -O3 -DNDEBUG \
  -I. -Iwasm \
  -include algorithm -include cassert -include iterator \
  -sUSE_BOOST_HEADERS=1 \
  -sMODULARIZE=1 \
  -sEXPORT_NAME=createMusicTheoryModule \
  -sALLOW_MEMORY_GROWTH=1 \
  -sEXPORTED_FUNCTIONS=_music_scale_names,_music_chord_type_names,_music_note_names,_music_relations \
  -sEXPORTED_RUNTIME_METHODS=UTF8ToString \
  wasm/musictheory_wasm.cpp musicchord.cpp musicnote.cpp musicscale.cpp \
  -o docs/app/musictheory_wasm.js

echo "Created docs/app/musictheory_wasm.js and docs/app/musictheory_wasm.wasm"
