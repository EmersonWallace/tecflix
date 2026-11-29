import { FormEvent, useState } from 'react';
import { ApiError } from '../api';
import { uploadVideo } from '../videoActions';
import type { User, Visibility } from '../types';

interface Props {
  user: User;
  onUploaded: () => void;
}

export function UploadForm({ user, onUploaded }: Props) {
  const [busy, setBusy] = useState(false);
  const [message, setMessage] = useState<string | null>(null);

  const submit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    const formElement = event.currentTarget;
    const form = new FormData(formElement);
    const file = form.get('file') as File;
    setBusy(true);
    setMessage(null);
    try {
      await uploadVideo(user, file, {
        title: String(form.get('title')),
        topic: String(form.get('topic')),
        tags: String(form.get('tags')).split(',').map((t) => t.trim()).filter(Boolean),
        visibility: String(form.get('visibility')) as Visibility,
      });
      formElement.reset();
      onUploaded();
    } catch (e) {
      const status = e instanceof ApiError ? e.status : 0;
      setMessage(
        status === 409
          ? 'No hay espacio suficiente en tu cuota.'
          : status === 503
            ? 'El servidor está procesando otros videos. Intenta de nuevo en unos segundos.'
            : (e as Error).message,
      );
    } finally {
      setBusy(false);
    }
  };

  return (
    <form className="upload" onSubmit={submit}>
      <h3>Subir un video</h3>
      <input name="file" type="file" accept="video/*" required />
      <input name="title" placeholder="Título" required maxLength={120} />
      <input name="topic" placeholder="Tema" maxLength={60} />
      <input name="tags" placeholder="Etiquetas separadas por coma" />
      <select name="visibility" defaultValue="private" aria-label="Quién puede verlo">
        <option value="private">Solo yo</option>
        <option value="public">Cualquier usuario</option>
      </select>
      {message && <p role="alert" className="error">{message}</p>}
      <button className="primary" disabled={busy}>{busy ? 'Procesando…' : 'Subir video'}</button>
    </form>
  );
}
