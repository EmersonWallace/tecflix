#!/bin/sh
# Compila e instala el driver mongocxx en $PREFIX (por defecto /opt/mongocxx). Requiere libmongoc-dev y libbson-dev.
set -e
PREFIX="${PREFIX:-/opt/mongocxx}"
VERSION="${MONGOCXX_VERSION:-3.10.2}"
WORK="$(mktemp -d)"
curl -sL "https://github.com/mongodb/mongo-cxx-driver/releases/download/r${VERSION}/mongo-cxx-driver-r${VERSION}.tar.gz" | tar xz -C "$WORK"
cmake -S "$WORK/mongo-cxx-driver-r${VERSION}" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=20 \
  -DBUILD_VERSION="$VERSION" -DENABLE_TESTS=OFF -DENABLE_EXAMPLES=OFF -DBUILD_SHARED_LIBS=ON \
  -DENABLE_UNINSTALL=OFF -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build "$WORK/build" -j"$(nproc)"
cmake --install "$WORK/build"
rm -rf "$WORK"
