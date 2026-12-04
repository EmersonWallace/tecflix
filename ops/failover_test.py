#!/usr/bin/env python3
"""Prueba de caída de instancias con el clúster local (ops/cluster.sh up).

Mientras un cliente pide datos continuamente a través del balanceador, se "mata" una instancia de usuarios
y una de streaming. Se cuenta cuántas peticiones fallan. Uso: ops/failover_test.py [muestra.mp4]
"""
import http.client, json, os, subprocess, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CLUSTER = os.path.join(ROOT, "ops", "cluster.sh")
sample = sys.argv[1] if len(sys.argv) > 1 else "/tmp/failover-sample.mp4"
if not os.path.exists(sample):
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc=duration=8:size=640x360:rate=24",
                    "-f", "lavfi", "-i", "sine=duration=8", "-c:v", "libx264", "-c:a", "aac", sample], check=True)

def call(port, method, path, body=None, token=None, raw=False, timeout=60):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=timeout)
    headers = {"Authorization": f"Bearer {token}"} if token else {}
    if body is not None and not raw:
        body = json.dumps(body)
    conn.request(method, path, body=body, headers=headers)
    res = conn.getresponse()
    data = res.read()
    conn.close()
    return res.status, data

USERS, META, STREAM = 9081, 9082, 9083
email = f"failover.{int(time.time())}@tec.cr"
assert call(USERS, "POST", "/users", {"email": email, "name": "F", "password": "clave-segura"})[0] == 201
status, data = call(USERS, "POST", "/auth/login", {"email": email, "password": "clave-segura"})
login = json.loads(data); token, uid = login["token"], login["user"]["id"]
status, data = call(META, "POST", "/videos", {"title": "failover", "visibility": "public"}, token)
vid = json.loads(data)["id"]
with open(sample, "rb") as f:
    status, data = call(STREAM, "POST", f"/videos/{vid}/upload", f.read(), token, raw=True, timeout=180)
assert status == 200, f"subida falló: {status} {data[:100]}"
print(f"Preparado: usuario {uid}, video {vid} subido a través del balanceador")

results = {"usuarios": [], "streaming": []}
stop = threading.Event()

def hammer(name, port, path):
    while not stop.is_set():
        try:
            status, _ = call(port, "GET", path, token=token, timeout=5)
        except Exception as e:  # error de conexión visible para el cliente
            status = f"ERR:{type(e).__name__}"
        results[name].append((time.time(), status))
        time.sleep(0.02)

threads = [threading.Thread(target=hammer, args=("usuarios", USERS, f"/users/{uid}")),
           threading.Thread(target=hammer, args=("streaming", STREAM, f"/stream/{vid}/manifest.mpd"))]
for t in threads: t.start()
t0 = time.time()
time.sleep(3);  print(f"t+{time.time()-t0:.1f}s  matando usuarios-a");  subprocess.run([CLUSTER, "kill", "usuarios", "a"], check=True)
time.sleep(3);  print(f"t+{time.time()-t0:.1f}s  matando streaming-a"); subprocess.run([CLUSTER, "kill", "streaming", "a"], check=True)
time.sleep(4)
stop.set()
for t in threads: t.join()

ok = True
for name, rows in results.items():
    bad = [r for r in rows if r[1] != 200]
    print(f"{name:10} peticiones={len(rows):5d}  fallidas={len(bad)}  {[b[1] for b in bad][:5]}")
    ok &= len(bad) == 0

# Tras las caídas, el sistema sigue aceptando escrituras y conserva los datos previos.
status, _ = call(USERS, "POST", "/users", {"email": "despues." + email, "name": "D", "password": "clave-segura"})
print("registro tras la caída:", status)
status, data = call(USERS, "POST", "/auth/login", {"email": email, "password": "clave-segura"})
print("login del usuario previo tras la caída:", status)
ok &= status == 200
print("RESULTADO:", "SIN PÉRDIDA DE SERVICIO" if ok else "HUBO PETICIONES FALLIDAS")
sys.exit(0 if ok else 1)
