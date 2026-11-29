import { FormEvent, useState } from 'react';
import { videosApi } from '../api';
import { deleteVideo } from '../videoActions';
import type { User, Video, Visibility } from '../types';

interface Props {
  user: User;
  video: Video;
  onChanged: () => void;
}

export function VideoEditor({ user, video, onChanged }: Props) {
  const [error, setError] = useState<string | null>(null);

  const save = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    const form = new FormData(event.currentTarget);
    try {
      await videosApi.update(video.id, {
        title: String(form.get('title')),
        topic: String(form.get('topic')),
        tags: String(form.get('tags')).split(',').map((t) => t.trim()).filter(Boolean),
        visibility: String(form.get('visibility')) as Visibility,
      });
      setError(null);
      onChanged();
    } catch (e) {
      setError((e as Error).message);
    }
  };

  const remove = async () => {
    if (!window.confirm(`¿Eliminar "${video.title}"? Esta acción no se puede deshacer.`)) return;
    try {
      await deleteVideo(user, video);
      onChanged();
    } catch (e) {
      setError((e as Error).message);
    }
  };

  return (
    <form key={video.id} className="editor" onSubmit={save}>
      <input name="title" defaultValue={video.title} required maxLength={120} aria-label="Título" />
      <input name="topic" defaultValue={video.topic} maxLength={60} aria-label="Tema" />
      <input name="tags" defaultValue={video.tags.join(', ')} aria-label="Etiquetas" />
      <select name="visibility" defaultValue={video.visibility} aria-label="Visibilidad">
        <option value="private">Solo yo</option>
        <option value="public">Cualquier usuario</option>
      </select>
      {error && <p role="alert" className="error">{error}</p>}
      <div className="row">
        <button className="primary">Guardar cambios</button>
        <button type="button" className="danger" onClick={remove}>Eliminar video</button>
      </div>
    </form>
  );
}
