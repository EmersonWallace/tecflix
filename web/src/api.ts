import type { SortField, User, Video, VideoDraft, VideoPage } from './types';

const USERS_URL = import.meta.env.VITE_USERS_URL ?? 'http://localhost:8081';
const METADATA_URL = import.meta.env.VITE_METADATA_URL ?? 'http://localhost:8082';
const STREAMING_URL = import.meta.env.VITE_STREAMING_URL ?? 'http://localhost:8083';

export class ApiError extends Error {
  constructor(
    message: string,
    readonly status: number,
  ) {
    super(message);
  }
}

let authToken: string | null = sessionStorage.getItem('tecflix.token');

export function setToken(token: string | null): void {
  authToken = token;
  if (token) sessionStorage.setItem('tecflix.token', token);
  else sessionStorage.removeItem('tecflix.token');
}

export const getToken = (): string | null => authToken;

async function request<T>(base: string, path: string, init: RequestInit = {}): Promise<T> {
  const headers = new Headers(init.headers);
  if (authToken) headers.set('Authorization', `Bearer ${authToken}`);
  const response = await fetch(`${base}${path}`, { ...init, headers });
  if (!response.ok) {
    const body = await response.json().catch(() => ({ error: response.statusText }));
    throw new ApiError(body.error ?? 'Error inesperado', response.status);
  }
  return response.status === 204 ? (undefined as T) : ((await response.json()) as T);
}

const json = (method: string, body: unknown): RequestInit => ({
  method,
  body: JSON.stringify(body),
});

export const usersApi = {
  register: (email: string, name: string, password: string) =>
    request<User>(USERS_URL, '/users', json('POST', { email, name, password })),
  login: (email: string, password: string) =>
    request<{ token: string; user: User }>(USERS_URL, '/auth/login', json('POST', { email, password })),
  get: (id: number) => request<User>(USERS_URL, `/users/${id}`),
  reserve: (id: number, bytes: number) =>
    request<void>(USERS_URL, `/users/${id}/storage/reserve`, json('POST', { bytes })),
  release: (id: number, bytes: number) =>
    request<void>(USERS_URL, `/users/${id}/storage/release`, json('POST', { bytes })),
};

export const videosApi = {
  list: (sort: SortField, ascending: boolean, page: number, pageSize: number) =>
    request<VideoPage>(
      METADATA_URL,
      `/videos?sort=${sort}&order=${ascending ? 'asc' : 'desc'}&page=${page}&pageSize=${pageSize}`,
    ),
  create: (draft: VideoDraft, author: string, sizeBytes: number) =>
    request<Video>(METADATA_URL, '/videos', json('POST', { ...draft, author, sizeBytes })),
  update: (id: string, changes: Partial<VideoDraft> & { status?: string; durationSeconds?: number }) =>
    request<Video>(METADATA_URL, `/videos/${id}`, json('PUT', changes)),
  remove: (id: string) => request<{ id: string; sizeBytes: number }>(METADATA_URL, `/videos/${id}`, { method: 'DELETE' }),
};

export const streamingApi = {
  upload: (id: string, file: File) =>
    request<{ durationSeconds: number; renditions: string[] }>(STREAMING_URL, `/videos/${id}/upload`, {
      method: 'POST',
      body: file,
      headers: { 'Content-Type': 'application/octet-stream' },
    }),
  manifestUrl: (id: string) => `${STREAMING_URL}/stream/${id}/manifest.mpd`,
  removeFiles: (id: string) => request<void>(STREAMING_URL, `/videos/${id}/files`, { method: 'DELETE' }),
};
