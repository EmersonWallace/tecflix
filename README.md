# Tecflix

Sistema de streaming de video del curso CE 2103 (TEC). Especificación completa en [`SPEC.md`](SPEC.md).

```
web/            React + TypeScript + Shaka Player
api-usuarios/   C++: usuarios, cuota, árbol B en disco
api-metadata/   C++: metadata de videos (MongoDB)
api-streaming/  C++: transcodificación DASH con FFmpeg y entrega
common/         C++: tokens firmados, métricas, servidor HTTP instrumentado
ops/            docker-compose con MongoDB, Prometheus y Grafana
```

## Requisitos
CMake ≥ 3.20, g++ con C++20, OpenSSL, protobuf, libcurl, FFmpeg/ffprobe en el PATH, Node 20+.
OpenTelemetry C++ y mongocxx no vienen en los repositorios de Ubuntu: `scripts/install-otel.sh` y
`scripts/install-mongocxx.sh` los compilan e instalan en `/opt/otel` y `/opt/mongocxx`. Las demás
dependencias C++ (cpp-httplib, nlohmann/json, Catch2) las descarga CMake.

## Ejecutar en desarrollo
```bash
sudo apt-get install -y cmake libssl-dev libprotobuf-dev protobuf-compiler libcurl4-openssl-dev \
  nlohmann-json3-dev libmongoc-dev libbson-dev ffmpeg
sudo ./scripts/install-otel.sh && sudo ./scripts/install-mongocxx.sh   # una sola vez (lento)

export TOKEN_SECRET=cambia-esto                  # el mismo valor para los tres APIs
export OTEL_EXPORTER_OTLP_ENDPOINT=http://localhost:4318   # opcional: sin él no se exporta telemetría
for s in api-usuarios api-metadata api-streaming; do
  cmake -S $s -B $s/build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="/opt/otel;/opt/mongocxx" \
        $([ $s = api-metadata ] && echo -DTECFLIX_WITH_MONGO=ON)
  cmake --build $s/build-release -j
done
./api-usuarios/build-release/api_usuarios  &     # :8081  (DATA_DIR=./data, INDEX_CACHE_PAGES=128)
MONGO_URI=mongodb://localhost:27017 ./api-metadata/build-release/api_metadata &   # :8082
./api-streaming/build-release/api_streaming &    # :8083  (MEDIA_DIR=./media, ACCESS_CACHE_SECONDS=30)
cd web && npm install && npm run dev             # :5173
```
Sin `MONGO_URI` metadata usa memoria (solo desarrollo). Para compilar sin OpenTelemetry: `-DTECFLIX_WITH_OTEL=OFF`.

`docker compose -f ops/docker-compose.yml up -d` levanta el dashboard de Aspire (http://localhost:18888, recibe
OTLP en :4318), MongoDB, Prometheus (:9090) y Grafana (:3000).

## Pruebas
```bash
ctest --test-dir api-usuarios/build --output-on-failure   # igual para metadata y streaming
cd web && npm test
cd e2e && npm ci && npx playwright test                    # requiere Google Chrome, FFmpeg y los binarios Release
```
Cobertura de líneas medida con gcovr (excluye `main.cpp` y el repositorio Mongo): usuarios 97,6 %, metadata 98,8 %,
streaming 96,9 %. La prueba contra MongoDB real solo corre si existe `MONGO_URI`.

## Estado de la v1.0
| Área | Estado |
|---|---|
| API usuarios (árbol B, cuota, auth) | Implementada y probada |
| API metadata | Implementada y probada; `MongoVideoRepository` **compila** y la conversión BSON se verificó, pero **nunca se ejecutó contra un servidor MongoDB** (se ejecutará en CI con `mongo:7`) |
| API streaming (DASH, control de acceso) | Implementada y probada de extremo a extremo con FFmpeg real |
| OpenTelemetry | Trazas y métricas OTLP verificadas contra un receptor propio (propagación `traceparent` entre servicios incluida); **no probado contra el dashboard de Aspire** |
| Web | Compila, typecheck y pruebas unitarias OK; **no se ha ejecutado en un navegador** |
| Playwright | Escrito y con tipos verificados; **no se pudo ejecutar** (sin navegador en el entorno de desarrollo) |
| CI | Pipeline escrito; **no ejecutado en GitHub** |

## v2.0
Rama `version-2.0` (tag `v2.0`). Detalle, decisiones y método de medición en [`docs/v2-guia.md`](docs/v2-guia.md).
```bash
ops/cluster.sh up && python3 ops/failover_test.py && ops/cluster.sh down   # redundancia con caída de instancias
k6 run -e SAMPLE=load-tests/muestra.mp4 load-tests/limits.js               # pruebas de carga
```
| Área | Estado |
|---|---|
| Redundancia usuarios y streaming (2 instancias, nginx) | Implementada; prueba de caída local: 0 peticiones fallidas |
| Redundancia de metadata (MongoDB replica set) | Configuración escrita en `ops/mongo-replica/`, **nunca ejecutada** |
| Optimizaciones | 6 implementadas; 3 medidas con una sola corrida, 3 **sin medir** |
| Pruebas de carga 1 vs 2 servidores | Escenarios k6 escritos; **no ejecutados** (los números deben salir del hardware real) |
| Paper | **A cargo del equipo** |
