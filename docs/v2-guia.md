# Guía de la v2.0

Qué cambió respecto a la v1.0 (tag `v1.0`), cómo reproducirlo y cómo medirlo. La rama `version-2.0` conserva un commit por
cambio para poder comparar cualquier optimización con su commit anterior.

## 1. Eliminación de puntos únicos de falla

| Componente | Cómo se logra la redundancia | Qué sigue siendo un punto único |
|---|---|---|
| web | estática: cualquier servidor web o CDN | — |
| api-usuarios | 2 instancias sobre el **mismo directorio de datos**. `FileLock` (flock) da exclusión entre procesos; antes de cada operación se relee el encabezado del índice y se descarta la caché si cambió la `generation` | el almacenamiento compartido |
| api-streaming | 2 instancias con `MEDIA_DIR` compartido; sin estado propio (tokens firmados, caché de acceso solo local) | el almacenamiento compartido |
| api-metadata | instancias sin estado; los datos viven en MongoDB (replica set, `ops/mongo-replica/`) | el replica set si no tiene mayoría |
| entrada | nginx reparte y reintenta en el otro servidor si falla la conexión | el propio nginx (usar una IP virtual con keepalived o DNS con dos balanceadores) |

Decisiones que conviene justificar en el paper:
- **Tokens sin sesión** (HMAC): cualquier instancia valida cualquier token; no hace falta sesión pegajosa.
- **flock sobre almacenamiento compartido** en vez de replicar el árbol B: más simple y consistente, pero depende de que el
  sistema de archivos implemente bien `flock` (NFSv4, CephFS y GlusterFS lo hacen, con matices) y mantiene un punto único en el
  almacenamiento. La alternativa (replicar el índice entre nodos con un protocolo de consenso) es mucho más compleja.
- **Detección pasiva de fallos** en nginx open source: la primera petición que cae en el servidor muerto se reintenta en el otro.
- Las escrituras de usuarios se serializan globalmente (un solo escritor a la vez entre instancias): es el límite de
  escalabilidad del diseño y algo que las pruebas de carga deberían mostrar.

### Probarlo en una sola máquina
```bash
ops/cluster.sh up                 # 2 instancias de cada API + nginx (puertos 9081/9082/9083)
python3 ops/failover_test.py      # mata una instancia de usuarios y otra de streaming bajo carga
ops/cluster.sh status && ops/cluster.sh down
```
Sin `MONGO_URI` solo se levanta una instancia de metadata (la memoria no se comparte). Con un replica set:
`MONGO_URI="mongodb://…/?replicaSet=rs0" ops/cluster.sh up`.

En el entorno de desarrollo de esta guía se verificó: **0 peticiones fallidas** al matar `usuarios-a` y `streaming-a` con
carga continua (≈600 peticiones), y el registro y el login siguieron funcionando. No se verificó metadata con Mongo.

## 2. Mejoras de rendimiento

Cada una es un commit (`git log --oneline v1.0..version-2.0`). Para medir "antes" y "después" compile ambos commits
(`git worktree add /tmp/antes <commit-previo>`) y ejecute el mismo escenario de k6.

| # | Cambio | Dónde | Se espera que mejore |
|---|---|---|---|
| 1 | Pool de hilos HTTP configurable, 64 por defecto (`HTTP_THREADS`) | `common/instrumented_server.hpp` | latencia de cola y throughput con muchas conexiones keep-alive |
| 2 | Hash PBKDF2 calculado fuera del lock del repositorio | `user_repository.cpp` | latencia de lecturas mientras hay registros |
| 3 | Caché LRU del árbol B de 4096 páginas (`INDEX_CACHE_PAGES`) | `api-usuarios/src/main.cpp` | búsquedas por id/correo |
| 4 | Conexiones persistentes hacia metadata (`ConnectionPool`) | `api-streaming` | fallos del caché de acceso |
| 5 | Segmentos por bloques con ETag/304 y `Cache-Control` | `streaming_routes.cpp` | memoria y ancho de banda de reproducción |
| 6 | Límite de transcodificaciones con cola acotada y 503 (`MAX_TRANSCODES`, `MAX_TRANSCODE_QUEUE`) | `transcode_limiter.*` | estabilidad bajo subidas simultáneas |

Probado y **descartado**: escritura diferida del árbol B (sin mejora medible; ver el commit `revert`).

Mediciones hechas al desarrollar (1 núcleo y 3 GB de RAM, **una corrida por configuración; úselas solo como orientación,
no como resultados del proyecto**):

| Prueba | Antes | Después |
|---|---|---|
| k6 `users.js`, 20 lectores + 5 registros/s: peticiones/s (8 → 64 hilos, mismo binario) | 44,8 | 372,7 |
| misma prueba: latencia máxima de `GET /users/{id}` | 34,8 s | 416 ms |
| misma prueba: p95 de `GET /users/{id}` (v1.0 → v2.0, con mezcla de cambios 2 y 3) | 47 ms | 2,5 ms |
| `btree_bench`, 50 000 claves: búsquedas/s con caché de 128 → 1024 → 8192 páginas | 627 mil | 1,06 M → 4,15 M |

Las mejoras 4, 5 y 6 tienen pruebas unitarias pero **nadie las ha medido todavía**: les toca encontrar su efecto con el dashboard.

## 3. Pruebas de carga (k6)

Escenarios en `load-tests/`:
- `users.js`: lectores concurrentes + registros por segundo (`READERS`, `SIGNUPS_PER_S`, `DURATION`).
- `streaming.js`: espectadores que piden manifest y segmentos. `ACCESS_CACHE_SECONDS=0` en el API fuerza la consulta a metadata en cada petición.
- `limits.js`: tasa de llegadas que sube por escalones (`MAX_RATE`, `STEP_DURATION`) con mezcla 50 % reproducción / 30 % listado / 20 % usuario.

```bash
./load-tests/make-sample.sh                                  # video de 30 s para los escenarios
# un servidor:
k6 run -e SAMPLE=load-tests/muestra.mp4 -e MAX_RATE=200 --summary-export=1srv.json load-tests/limits.js
# dos servidores detrás del balanceador:
k6 run -e USERS_URL=http://LB:9081 -e METADATA_URL=http://LB:9082 -e STREAMING_URL=http://LB:9083 \
       -e SAMPLE=load-tests/muestra.mp4 -e MAX_RATE=200 --summary-export=2srv.json load-tests/limits.js
```
Método sugerido para encontrar el límite y documentarlo:
1. Fije el hardware y anótelo (núcleos, RAM, red, dónde corre k6: **no en la misma máquina que el servidor**).
2. Suba `MAX_RATE` hasta ver que `http_req_failed` supera 1 % o el p95 pasa de su umbral; el escalón anterior es el límite.
3. Repita cada configuración al menos 3 veces y reporte mediana y dispersión.
4. Mientras corre, observe el dashboard (Aspire en :18888, Grafana en :3000) para identificar qué componente se satura
   (CPU de FFmpeg, hilos HTTP, el lock de usuarios, MongoDB).
5. Repita con un servidor y con dos, y explique las diferencias (el lock global de escritura de usuarios limita la ganancia).
