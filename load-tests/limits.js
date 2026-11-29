// Escenario 3: búsqueda del límite del sistema. La tasa de llegadas sube por escalones hasta que se
// degrada la latencia o aparecen rechazos. Compárese el mismo escenario contra 1 servidor y contra 2
// (detrás del balanceador) cambiando las variables *_URL.
//   k6 run -e USERS_URL=http://lb:9081 -e METADATA_URL=http://lb:9082 -e STREAMING_URL=http://lb:9083 \
//          -e SAMPLE=muestra.mp4 -e MAX_RATE=200 load-tests/limits.js
import http from 'k6/http';
import { check } from 'k6';
import { authHeaders, METADATA, signUp, STREAMING, uploadVideo, USERS } from './lib.js';

const sample = open(__ENV.SAMPLE || './muestra.mp4', 'b');
const maxRate = Number(__ENV.MAX_RATE || 100);
const step = Math.max(1, Math.round(maxRate / 5));
const stage = (target) => ({ target, duration: __ENV.STEP_DURATION || '30s' });

export const options = {
  scenarios: {
    escalera: {
      executor: 'ramping-arrival-rate',
      startRate: step,
      timeUnit: '1s',
      preAllocatedVUs: 50,
      maxVUs: Number(__ENV.MAX_VUS || 500),
      stages: [1, 2, 3, 4, 5].map((n) => stage(n * step)),
    },
  },
  // Umbrales deliberadamente laxos: la prueba termina y el resumen muestra dónde se rompió el sistema.
  thresholds: {
    http_req_failed: [{ threshold: 'rate<0.05', abortOnFail: false }],
    http_req_duration: [{ threshold: 'p(95)<2000', abortOnFail: false }],
  },
};

export function setup() {
  const session = signUp(`limite.${Date.now()}@carga.cr`);
  return { ...session, videoId: uploadVideo(session.token, 'Video de límites', sample) };
}

// Mezcla realista: 50 % reproducción, 30 % listado, 20 % consulta de usuario.
export default function (data) {
  const dice = Math.random();
  if (dice < 0.5) {
    const res = http.get(`${STREAMING}/stream/${data.videoId}/manifest.mpd`, { headers: authHeaders(data.token), tags: { op: 'manifest' } });
    check(res, { 'manifest ok': (r) => r.status === 200 });
  } else if (dice < 0.8) {
    const res = http.get(`${METADATA}/videos?sort=title&order=asc&pageSize=12`, { headers: authHeaders(data.token), tags: { op: 'listado' } });
    check(res, { 'listado ok': (r) => r.status === 200 });
  } else {
    const res = http.get(`${USERS}/users/${data.id}`, { headers: authHeaders(data.token), tags: { op: 'usuario' } });
    check(res, { 'usuario ok': (r) => r.status === 200 });
  }
}
