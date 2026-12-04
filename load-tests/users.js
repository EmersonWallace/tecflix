// Escenario 1: API de usuarios. Mezcla inicios de sesión, consultas y registros concurrentes.
//   k6 run -e USERS_URL=http://host:8081 load-tests/users.js
import http from 'k6/http';
import { check, sleep } from 'k6';
import { Trend } from 'k6/metrics';
import { authHeaders, signUp, USERS } from './lib.js';

const getLatency = new Trend('get_user_latency', true);

export const options = {
  scenarios: {
    lectores: { executor: 'constant-vus', vus: Number(__ENV.READERS || 20), duration: __ENV.DURATION || '30s', exec: 'reader' },
    registros: { executor: 'constant-arrival-rate', rate: Number(__ENV.SIGNUPS_PER_S || 5), timeUnit: '1s',
                 duration: __ENV.DURATION || '30s', preAllocatedVUs: 20, exec: 'registrar' },
  },
  thresholds: { http_req_failed: ['rate<0.01'], get_user_latency: ['p(95)<500'] },
};

export function setup() {
  return signUp(`lectura.${Date.now()}@carga.cr`);
}

export function reader(session) {
  const res = http.get(`${USERS}/users/${session.id}`, { headers: authHeaders(session.token) });
  getLatency.add(res.timings.duration);
  check(res, { 'consulta 200': (r) => r.status === 200 });
  sleep(0.05);
}

let counter = 0;
export function registrar() {
  const email = `u${__VU}.${__ITER}.${Date.now()}.${counter++}@carga.cr`;
  const res = http.post(`${USERS}/users`, JSON.stringify({ email, name: 'Nuevo', password: 'clave-de-carga-1' }),
                        { headers: { 'Content-Type': 'application/json' } });
  check(res, { 'registro 201': (r) => r.status === 201 });
}
