#!/bin/sh
# Levanta/baja un "clúster" local de la v2.0: dos instancias (A y B) de cada API y nginx como balanceador.
# Las dos instancias de cada API comparten datos (DATA_DIR / MEDIA_DIR), como lo harían dos máquinas con
# almacenamiento compartido. Uso:  ops/cluster.sh up|down|status|kill <usuarios|metadata|streaming> <a|b>
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
RUN="${RUN_DIR:-/tmp/tecflix-cluster}"
BIN_USERS="${USERS_BIN:-$ROOT/api-usuarios/build-release/api_usuarios}"
BIN_METADATA="${METADATA_BIN:-$ROOT/api-metadata/build-release/api_metadata}"
BIN_STREAMING="${STREAMING_BIN:-$ROOT/api-streaming/build-release/api_streaming}"
export TOKEN_SECRET="${TOKEN_SECRET:-cluster-secret}"
mkdir -p "$RUN"

start() { # nombre binario puerto [VAR=valor ...]
  name=$1; bin=$2; port=$3; shift 3
  env PORT=$port "$@" "$bin" >"$RUN/$name.log" 2>&1 &
  echo $! >"$RUN/$name.pid"
}

case "$1" in
  up)
    for inst in a b; do
      [ $inst = a ] && off=0 || off=10000
      start usuarios-$inst  "$BIN_USERS"     $((8081+off)) DATA_DIR="$RUN/shared/users"
      # Sin MongoDB cada instancia de metadata tendría su propia memoria (datos divergentes): solo se
      # levanta la segunda cuando hay un MONGO_URI compartido (idealmente un replica set).
      if [ $inst = a ] || [ -n "$MONGO_URI" ]; then
        start metadata-$inst "$BIN_METADATA" $((8082+off)) ${MONGO_URI:+MONGO_URI=$MONGO_URI}
      else
        echo "AVISO: sin MONGO_URI, metadata corre con una sola instancia (la memoria no se comparte)"
      fi
      start streaming-$inst "$BIN_STREAMING" $((8083+off)) MEDIA_DIR="$RUN/shared/media" METADATA_URL=http://127.0.0.1:9082
    done
    sed "s#__RUNDIR__#$RUN#g" "$ROOT/ops/nginx/nginx.conf" >"$RUN/nginx.conf"
    nginx -c "$RUN/nginx.conf" -p "$RUN" -g 'daemon on;'
    echo "Clúster arriba. Balanceador: usuarios :9081, metadata :9082, streaming :9083" ;;
  down)
    [ -f "$RUN/nginx.pid" ] && kill "$(cat "$RUN/nginx.pid")" 2>/dev/null || true
    for f in "$RUN"/*.pid; do [ "$f" = "$RUN/nginx.pid" ] && continue; kill "$(cat "$f")" 2>/dev/null || true; done
    echo "Clúster detenido" ;;
  kill)  # simula la caída de una instancia: ops/cluster.sh kill usuarios a
    kill -9 "$(cat "$RUN/$2-$3.pid")" && echo "Instancia $2-$3 eliminada" ;;
  status)
    for f in "$RUN"/*.pid; do n=$(basename "$f" .pid); if kill -0 "$(cat "$f")" 2>/dev/null; then echo "$n: activo"; else echo "$n: caído"; fi; done ;;
  *) echo "uso: $0 up|down|status|kill <servicio> <a|b>"; exit 1 ;;
esac
