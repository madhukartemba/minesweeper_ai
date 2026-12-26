#!/usr/bin/env bash
# Compiles the solver to WebAssembly. Needs Emscripten (https://emscripten.org), for
# example: source ~/emsdk/emsdk_env.sh
set -euo pipefail
cd "$(dirname "$0")"
em++ engine/engine.cpp -std=gnu++17 -O3 -fwasm-exceptions -Wno-vla-cxx-extension \
  -sENVIRONMENT=worker -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=4MB -sFILESYSTEM=0 \
  -sMODULARIZE -sEXPORT_NAME=createEngine \
  -sEXPORTED_RUNTIME_METHODS=HEAP32,HEAPF32,UTF8ToString \
  -o public/engine.js
ls -l public/engine.js public/engine.wasm
