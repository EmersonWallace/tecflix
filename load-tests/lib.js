// Utilidades compartidas por los escenarios k6.
import http from 'k6/http';
import { check, fail } from 'k6';

export const USERS = __ENV.USERS_URL || 'http://127.0.0.1:8081';
export const METADATA = __ENV.METADATA_URL || 'http://127.0.0.1:8082';
export const STREAMING = __ENV.STREAMING_URL || 'http://127.0.0.1:8083';

const JSON_HEADERS = { 'Content-Type': 'application/json' };

export function authHeaders(token) {
  return { Authorization: `Bearer ${token}` };
}

/** Registra (si hace falta) e inicia sesión. Devuelve { token, id }. */
export function signUp(email, password = 'clave-de-carga-1') {
  http.post(`${USERS}/users`, JSON.stringify({ email, name: 'Carga', password }), { headers: JSON_HEADERS });
  const login = http.post(`${USERS}/auth/login`, JSON.stringify({ email, password }), { headers: JSON_HEADERS });
  if (!check(login, { 'login 200': (r) => r.status === 200 })) fail(`no se pudo iniciar sesión (${login.status})`);
  const body = login.json();
  return { token: body.token, id: body.user.id };
}

export function createVideo(token, title, visibility = 'public') {
  const res = http.post(`${METADATA}/videos`, JSON.stringify({ title, author: 'Carga', visibility }), {
    headers: { ...JSON_HEADERS, ...authHeaders(token) },
  });
  if (!check(res, { 'video creado': (r) => r.status === 201 })) fail(`no se pudo crear el video (${res.status})`);
  return res.json().id;
}

/** Sube y transcodifica un video; devuelve su id. */
export function uploadVideo(token, title, bytes) {
  const id = createVideo(token, title);
  const res = http.post(`${STREAMING}/videos/${id}/upload`, bytes, {
    headers: { ...authHeaders(token), 'Content-Type': 'application/octet-stream' },
    timeout: '300s',
  });
  if (!check(res, { 'subida 200': (r) => r.status === 200 })) fail(`falló la subida (${res.status}: ${res.body})`);
  return id;
}
