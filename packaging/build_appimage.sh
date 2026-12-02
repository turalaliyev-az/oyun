#!/usr/bin/env bash
# Reflex Arena AppImage yığımı.
# Docker (ubuntu:20.04, glibc 2.31) içində OpenCV 4.10 yığılır və oyun bütün asılılıqları
# ilə tək .AppImage faylına paketlənir → Ubuntu 20.04+ / Debian 11+ / Fedora 32+ üzərində
# heç bir quraşdırma olmadan işləyir.
# Nəticə: packaging/output/ReflexArena-x86_64.AppImage
set -euo pipefail
cd "$(dirname "$0")"
ROOT=$(cd .. && pwd)

echo "==> Konteyner yığılır (OpenCV 4.10, ~15-30 dəq)..."
docker build -t ra-appimage-ocv -f Dockerfile.build . 2>&1 | tail -20

echo "==> AppImage yığılır..."
docker run --rm -v "$ROOT":/src ra-appimage-ocv bash /src/packaging/appimage_inner.sh

echo "==> Hazırdır: $ROOT/packaging/output/ReflexArena-x86_64.AppImage"
