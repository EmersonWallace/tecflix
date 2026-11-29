# Tecflix — especificación (entrada para agentes de AI)

Este archivo es la fuente de verdad del proyecto (spec-driven development). Un agente debe leerlo completo
antes de modificar código y debe actualizarlo cuando una decisión de diseño cambie.

## 1. Objetivo
Sistema de streaming de video con cinco componentes. La v1.0 corre en una máquina; la v2.0 elimina los
puntos únicos de falla (todo salvo la web), mejora el rendimiento, agrega pruebas de carga, CI y pruebas funcionales.

| Componente | Tecnología | Puerto | Responsabilidad |
|---|---|---|---|
| web | React + TypeScript + Shaka Player | 5173 | UI: registro, login, lista paginada, subida, edición, reproducción |
| api-usuarios | C++20, cpp-httplib | 8081 | Usuarios y cuota. Archivo binario + **árbol B en disco** |
| api-metadata | C++20, MongoDB | 8082 | Metadata, orden y paginación |
| api-streaming | C++20, FFmpeg | 8083 | Transcodificación a DASH y entrega de segmentos |
| dashboard | OpenTelemetry (OTLP) → Aspire; Prometheus + Grafana | 18888/9090/3000 | Trazas, métricas de salud y desempeño |

## 2. Reglas de ingeniería (el incumplimiento se penaliza: 5 pts por mala práctica)
- Orientación a objetos: una clase, una responsabilidad. Dependencias por interfaz (p. ej. `VideoRepository`).
- Sin variables globales mutables, sin `new/delete` manual (RAII y `std::unique_ptr`), sin `using namespace` en headers.
- Nada de ejecutar comandos por shell: FFmpeg/ffprobe se lanzan con `posix_spawnp` y vector de argumentos.
- Toda entrada externa se valida (longitudes, formato, rangos). Los nombres de archivo vienen solo de `[0-9a-f]{32}` y `[A-Za-z0-9_.-]+`.
- Los handlers HTTP son delgados: la lógica vive en clases testeables sin red.
- TypeScript en modo `strict`, sin `any`; componentes pequeños; la lógica pura va en módulos sin dependencias del navegador.
- Cada clase nueva trae pruebas unitarias. Meta: 90 % de cobertura por componente.

## 3. Autenticación
Token sin estado `"<userId>.<expira>.<HMAC-SHA256 hex>"` emitido por api-usuarios en `POST /auth/login` y
validado por los tres APIs con el secreto compartido `TOKEN_SECRET` (sin sesiones en memoria → válido en cualquier réplica).
Se envía como `Authorization: Bearer <token>`. TTL: 12 h.

## 4. api-usuarios
Almacenamiento (`DATA_DIR`):
- `users.dat`: registros de tamaño fijo (`UserRecord`). Posición = `(id-1) * sizeof(UserRecord)`.
- `users.id.idx`: árbol B `id → offset`. `users.email.idx`: árbol B `FNV-1a64(correo normalizado) → offset` con sondeo lineal ante colisión.
- Árbol B: páginas de 1 KiB, grado mínimo t=16 (hasta 31 claves por nodo), caché LRU de lectura, escritura inmediata.
- Contraseñas: PBKDF2-HMAC-SHA256, 120 000 iteraciones, sal de 16 bytes por usuario.
- Baja de usuario: **lógica** (`deleted=1`). Decisión: la eliminación física en un árbol B añade complejidad sin beneficio medible aquí; el correo se libera porque el registro nuevo reemplaza la entrada del índice.
- Cuota fija (`QUOTA_BYTES`, 2 GiB por defecto). Ningún endpoint la modifica.

| Método y ruta | Descripción | Respuestas |
|---|---|---|
| `POST /users` `{email,name,password}` | Registrar | 201, 400, 409 |
| `POST /auth/login` `{email,password}` | Iniciar sesión → `{token,user}` | 200, 401 |
| `GET /users/{id}` | Consultar (solo el propio usuario) | 200, 401, 403, 404 |
| `PUT /users/{id}` `{name?,password?}` | Actualizar | 200, 400, 404 |
| `DELETE /users/{id}` | Eliminar | 204, 404 |
| `POST /users/{id}/storage/reserve` `{bytes}` | Reservar cuota | 204, 409 si excede |
| `POST /users/{id}/storage/release` `{bytes}` | Liberar cuota | 204 |

## 5. api-metadata
Modelo `Video`: `id, ownerId, author, title, topic, tags[], durationSeconds, uploadedAt, sizeBytes, visibility(public|private), status(processing|ready|failed)`.
- `VideoRepository` (interfaz) con `InMemoryVideoRepository` (pruebas/desarrollo) y `MongoVideoRepository` (producción, `MONGO_URI`).
- Índices Mongo: `(visibility, uploadedAt)`, `(ownerId)`, `(title)`. El orden y la paginación los hace la base, nunca el API en memoria.
- Un video privado ajeno se responde 404 (no revela existencia).

| Método y ruta | Descripción |
|---|---|
| `GET /videos?sort=title\|author\|uploadedAt&order=asc\|desc&page=1&pageSize=12` | Propios + públicos, paginado (máx. 50 por página) |
| `POST /videos` | Crear (estado `processing`) |
| `GET /videos/{id}` | Consultar (respeta visibilidad) |
| `PUT /videos/{id}` | Editar metadata, visibilidad, estado y duración (solo dueño) |
| `DELETE /videos/{id}` | Eliminar (solo dueño); devuelve `sizeBytes` para liberar cuota |

## 6. api-streaming
- `POST /videos/{id}/upload` (cuerpo binario, leído por bloques a disco): valida que el llamador sea el dueño (consulta a metadata), transcodifica con FFmpeg y borra el original.
- `LadderPlanner`: genera solo las calidades ≤ resolución de la fuente (240p…1080p). GOP fijo de 96 fotogramas y segmentos de 4 s alineados entre calidades.
- Salida MPEG-DASH: `MEDIA_DIR/<id>/manifest.mpd` + segmentos `.m4s`. Compatible con Shaka Player y dash.js.
- `GET /stream/{id}/{archivo}`: exige token; `AccessGuard` consulta metadata y **cachea 30 s** el veredicto por (video, usuario).
- `DELETE /videos/{id}/files`: borra el paquete DASH (solo dueño).

## 7. Flujo de subida (orquestado por la web)
1. `reserve` en usuarios (409 → mensaje de cuota). 2. `POST /videos` en metadata. 3. `upload` en streaming.
4. `PUT` metadata con `status=ready` y duración. Si cualquier paso falla se revierten los anteriores (metadata y cuota).

## 8. Observabilidad
Todos los APIs usan `common::Telemetry` (OpenTelemetry C++, exportador OTLP/HTTP, `OTEL_EXPORTER_OTLP_ENDPOINT`):
- **Trazas**: un span de servidor por petición; propagación W3C `traceparent` entrante y saliente (streaming → metadata comparte traza).
- **Métricas OTel**: `http.server.request.duration`, `http.server.request.count` y propias: `tecflix.btree.cache.hit/miss`,
  `tecflix.user.password_verify.seconds`, `tecflix.access.cache.hit/miss`, `tecflix.ffmpeg.transcode.seconds`.
- `/health` y `/metrics` (Prometheus) siguen disponibles para scrapeo directo.
Toda clase de dominio recibe un `MetricSink` (no depende del SDK); `InstrumentedServer` es el único punto de instrumentación HTTP.

## 9. Pendientes conocidos
- Transcodificación síncrona dentro de la petición de subida: candidato a cola de trabajos en la v2.0.
- `author` lo informa el cliente al crear el video; mejorar consultándolo a api-usuarios.
- `MongoVideoRepository` pendiente de ejecutarse contra un servidor real; Playwright pendiente de ejecutarse en CI.

## 10. v2.0 (implementada; detalle en `docs/v2-guia.md`)
- Dos instancias por API detrás de nginx (`ops/nginx/nginx.conf`, `ops/cluster.sh`). Usuarios comparte datos con `FileLock` +
  campo `generation` del índice (refresco de caché entre instancias); streaming comparte `MEDIA_DIR`; metadata depende de un
  MongoDB replica set (`ops/mongo-replica/`).
- Seis optimizaciones (un commit cada una) y una descartada con datos (escritura diferida del árbol B).
- Escenarios k6 en `load-tests/`; la medición de límites con 1 vs 2 servidores corresponde al equipo.
- Pendientes: ejecutar Mongo replica set, medir las optimizaciones 4-6, replicar o proteger el almacenamiento compartido,
  eliminar el balanceador como punto único (keepalived).
