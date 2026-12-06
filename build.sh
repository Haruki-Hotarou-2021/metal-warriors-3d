#!/usr/bin/env bash
# Uso: ./build.sh [linux|web]   (web requer emsdk ativo: source emsdk_env.sh)
set -e
case "${1:-linux}" in
  linux) cmake -B build-linux -DCMAKE_BUILD_TYPE=Release && cmake --build build-linux -j ;;
  web)   emcmake cmake -B build-web -DPLATFORM=Web -DCMAKE_BUILD_TYPE=Release && cmake --build build-web -j
         echo "Servir com: python3 -m http.server -d build-web 8080" ;;
esac
