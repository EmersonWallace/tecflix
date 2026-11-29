import { execFileSync } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { expect, Page, test } from '@playwright/test';

const stamp = Date.now();
const owner = { name: 'Ana Prueba', email: `ana.${stamp}@tec.cr`, password: 'clave-segura-1' };
const guest = { name: 'Beto Invitado', email: `beto.${stamp}@tec.cr`, password: 'clave-segura-2' };
const videoTitle = `Video de prueba ${stamp}`;
let sampleVideo = '';

async function register(page: Page, user: typeof owner) {
  await page.goto('/');
  await page.getByRole('button', { name: 'No tengo cuenta' }).click();
  await page.getByLabel('Nombre').fill(user.name);
  await page.getByLabel('Correo').fill(user.email);
  await page.getByLabel('Contraseña').fill(user.password);
  await page.getByRole('button', { name: 'Crear cuenta' }).click();
  await expect(page.getByRole('button', { name: 'Salir' })).toBeVisible();
}

async function signIn(page: Page, user: typeof owner) {
  await page.goto('/');
  await page.getByLabel('Correo').fill(user.email);
  await page.getByLabel('Contraseña').fill(user.password);
  await page.getByRole('button', { name: 'Entrar', exact: true }).click();
  await expect(page.getByRole('button', { name: 'Salir' })).toBeVisible();
}

test.describe.configure({ mode: 'serial' });

test.beforeAll(() => {
  // Video sintético de 6 s con audio, generado localmente (no se versiona ningún binario).
  sampleVideo = join(mkdtempSync(join(tmpdir(), 'tecflix-sample-')), 'muestra.mp4');
  execFileSync('ffmpeg', ['-hide_banner', '-loglevel', 'error', '-y', '-f', 'lavfi', '-i', 'testsrc=duration=6:size=640x360:rate=24',
    '-f', 'lavfi', '-i', 'sine=duration=6', '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-c:a', 'aac', sampleVideo]);
});

test('el acceso rechaza credenciales incorrectas', async ({ page }) => {
  await page.goto('/');
  await page.getByLabel('Correo').fill('nadie@tec.cr');
  await page.getByLabel('Contraseña').fill('clave-incorrecta');
  await page.getByRole('button', { name: 'Entrar', exact: true }).click();
  await expect(page.getByRole('alert')).toContainText(/invalid credentials/i);
});

test('un usuario se registra, sube un video privado y lo reproduce', async ({ page }) => {
  await register(page, owner);
  await expect(page.getByText('Aún no hay videos')).toBeVisible();

  await page.locator('input[type=file]').setInputFiles(sampleVideo);
  await page.getByPlaceholder('Título').fill(videoTitle);
  await page.getByPlaceholder('Tema').fill('pruebas');
  await page.getByRole('button', { name: 'Subir video' }).click();

  const item = page.getByRole('button', { name: new RegExp(videoTitle) });
  await expect(item).toBeVisible({ timeout: 120_000 });
  await expect(item).toContainText('privado');

  await item.click();
  const video = page.locator('video');
  await expect(video).toBeVisible();
  await video.evaluate((element: HTMLVideoElement) => element.play());
  await expect.poll(() => video.evaluate((element: HTMLVideoElement) => element.currentTime), { timeout: 30_000 }).toBeGreaterThan(0.5);
});

test('la cuota de almacenamiento se refleja tras subir', async ({ page }) => {
  await signIn(page, owner);
  await expect(page.locator('.quota')).toHaveAttribute('aria-label', /Espacio usado: \d+ KB de 50\.0 MB/);
});

test('un video privado no es visible para otro usuario hasta que se hace público', async ({ browser, page }) => {
  const guestContext = await browser.newContext();
  const guestPage = await guestContext.newPage();
  await register(guestPage, guest);
  await expect(guestPage.getByRole('button', { name: new RegExp(videoTitle) })).toHaveCount(0);

  await signIn(page, owner);
  await page.getByRole('button', { name: new RegExp(videoTitle) }).click();
  await page.getByLabel('Visibilidad').selectOption('public');
  await page.getByRole('button', { name: 'Guardar cambios' }).click();

  await guestPage.reload();
  await expect(guestPage.getByRole('button', { name: new RegExp(videoTitle) })).toBeVisible();
  await guestContext.close();
});

test('el dueño edita el título y elimina el video', async ({ page }) => {
  await signIn(page, owner);
  await page.getByRole('button', { name: new RegExp(videoTitle) }).click();

  await page.getByLabel('Título').fill(`${videoTitle} (editado)`);
  await page.getByRole('button', { name: 'Guardar cambios' }).click();
  const edited = page.getByRole('button', { name: new RegExp(`${videoTitle} \\(editado\\)`) });
  await expect(edited).toBeVisible();

  await edited.click();
  page.once('dialog', (dialog) => void dialog.accept());
  await page.getByRole('button', { name: 'Eliminar video' }).click();
  await expect(edited).toHaveCount(0);
  await expect(page.locator('.quota')).toHaveAttribute('aria-label', /Espacio usado: 0 KB/);
});
