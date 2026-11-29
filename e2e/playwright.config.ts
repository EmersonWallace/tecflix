import { defineConfig } from '@playwright/test';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

/**
 * Las pruebas levantan el sistema completo (3 APIs reales + web compilada) en datos temporales,
 * así que verifican la integración de extremo a extremo y no solo la interfaz.
 * Binarios: variables USERS_BIN / METADATA_BIN / STREAMING_BIN (por defecto, la compilación Release local).
 */
const secret = 'e2e-secret';
const workDir = mkdtempSync(join(tmpdir(), 'tecflix-e2e-'));
const bin = (name: string, fallback: string) => process.env[name] ?? fallback;

export default defineConfig({
  testDir: './tests',
  timeout: 180_000,
  expect: { timeout: 20_000 },
  fullyParallel: false,
  workers: 1,
  retries: process.env.CI ? 1 : 0,
  reporter: [['list'], ['html', { open: 'never' }]],
  use: {
    baseURL: 'http://127.0.0.1:4173',
    // Chrome estable: el Chromium de Playwright no incluye el códec H.264 que produce FFmpeg.
    channel: 'chrome',
    trace: 'retain-on-failure',
  },
  webServer: [
    {
      command: bin('USERS_BIN', '../api-usuarios/build-release/api_usuarios'),
      url: 'http://127.0.0.1:8081/health',
      env: { PORT: '8081', DATA_DIR: join(workDir, 'users'), TOKEN_SECRET: secret, QUOTA_BYTES: String(50 * 1024 * 1024) },
      reuseExistingServer: false,
    },
    {
      command: bin('METADATA_BIN', '../api-metadata/build-release/api_metadata'),
      url: 'http://127.0.0.1:8082/health',
      env: { PORT: '8082', TOKEN_SECRET: secret },
      reuseExistingServer: false,
    },
    {
      command: bin('STREAMING_BIN', '../api-streaming/build-release/api_streaming'),
      url: 'http://127.0.0.1:8083/health',
      env: { PORT: '8083', MEDIA_DIR: join(workDir, 'media'), TOKEN_SECRET: secret, METADATA_URL: 'http://127.0.0.1:8082' },
      reuseExistingServer: false,
    },
    {
      command: 'npm --prefix ../web run preview -- --host 127.0.0.1 --port 4173 --strictPort',
      url: 'http://127.0.0.1:4173',
      reuseExistingServer: false,
    },
  ],
});
