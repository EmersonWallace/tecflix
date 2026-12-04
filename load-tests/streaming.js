// Escenario 2: reproducción. Cada VU pide el manifest y varios segmentos de un video ya transcodificado.
//   k6 run -e SAMPLE=/ruta/muestra.mp4 load-tests/streaming.js
// Con ACCESS_CACHE_SECONDS=0 en el API se fuerza una consulta a metadata en cada segmento (peor caso).
import http from 'k6/http';
import { check, sleep } from 'k6';
import { authHeaders, signUp, STREAMING, uploadVideo } from './lib.js';

const sample = open(__ENV.SAMPLE || './muestra.mp4', 'b');

export const options = {
  scenarios: {
    espectadores: { executor: 'constant-vus', vus: Number(__ENV.VIEWERS || 20), duration: __ENV.DURATION || '30s' },
  },
  thresholds: { http_req_failed: ['rate<0.01'], http_req_duration: ['p(95)<1000'] },
};

export function setup() {
  const session = signUp(`espectador.${Date.now()}@carga.cr`);
  const videoId = uploadVideo(session.token, 'Video de carga', sample);
  return { ...session, videoId };
}

export default function (data) {
  const base = `${STREAMING}/stream/${data.videoId}`;
  const manifest = http.get(`${base}/manifest.mpd`, { headers: authHeaders(data.token) });
  check(manifest, { 'manifest 200': (r) => r.status === 200 });
  for (const file of ['init-stream0.m4s', 'chunk-stream0-00001.m4s', 'chunk-stream0-00002.m4s']) {
    const segment = http.get(`${base}/${file}`, { headers: authHeaders(data.token) });
    check(segment, { 'segmento 200': (r) => r.status === 200 });
  }
  sleep(0.2);
}
