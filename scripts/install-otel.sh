#!/bin/sh
# Compila e instala opentelemetry-cpp (OTLP/HTTP) en $PREFIX (por defecto /opt/otel). Tarda ~15 min en 1 núcleo;
# en CI el resultado se guarda en caché. Requiere: cmake, g++, git, libprotobuf-dev, protobuf-compiler,
# libcurl4-openssl-dev, nlohmann-json3-dev.
set -e
PREFIX="${PREFIX:-/opt/otel}"
VERSION="${OTEL_VERSION:-v1.16.1}"
WORK="$(mktemp -d)"
git clone --depth 1 --branch "$VERSION" https://github.com/open-telemetry/opentelemetry-cpp.git "$WORK/src"
cmake -S "$WORK/src" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=20 \
  -DBUILD_TESTING=OFF -DWITH_BENCHMARK=OFF -DWITH_EXAMPLES=OFF -DWITH_OTLP_HTTP=ON -DWITH_OTLP_GRPC=OFF \
  -DOPENTELEMETRY_INSTALL=ON -DWITH_ABSEIL=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DCMAKE_INSTALL_PREFIX="$PREFIX"
cmake --build "$WORK/build" -j"$(nproc)"
cmake --install "$WORK/build"
rm -rf "$WORK"
