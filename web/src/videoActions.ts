import { streamingApi, usersApi, videosApi } from './api';
import type { User, Video, VideoDraft } from './types';

/**
 * Subida en cuatro pasos. Si algún paso falla se deshacen los anteriores,
 * así nunca queda cuota consumida ni metadata huérfana.
 */
export async function uploadVideo(user: User, file: File, draft: VideoDraft): Promise<Video> {
  await usersApi.reserve(user.id, file.size); // 409 si excede la cuota
  let created: Video | null = null;
  try {
    created = await videosApi.create(draft, user.name, file.size);
    const result = await streamingApi.upload(created.id, file);
    return await videosApi.update(created.id, { status: 'ready', durationSeconds: result.durationSeconds });
  } catch (error) {
    if (created) await videosApi.remove(created.id).catch(() => undefined);
    await usersApi.release(user.id, file.size).catch(() => undefined);
    throw error;
  }
}

export async function deleteVideo(user: User, video: Video): Promise<void> {
  await streamingApi.removeFiles(video.id).catch(() => undefined);
  const removed = await videosApi.remove(video.id);
  await usersApi.release(user.id, removed.sizeBytes);
}
