import { useCallback, useEffect, useState } from 'react';
import { videosApi } from '../api';
import { formatDuration } from '../format';
import type { SortField, User, Video } from '../types';
import { Player } from './Player';
import { QuotaStrip } from './QuotaStrip';
import { UploadForm } from './UploadForm';
import { VideoEditor } from './VideoEditor';

const PAGE_SIZE = 8;

interface Props {
  user: User;
  onUserChanged: () => void;
  onSignOut: () => void;
}

export function Library({ user, onUserChanged, onSignOut }: Props) {
  const [videos, setVideos] = useState<Video[]>([]);
  const [total, setTotal] = useState(0);
  const [page, setPage] = useState(1);
  const [sort, setSort] = useState<SortField>('uploadedAt');
  const [ascending, setAscending] = useState(false);
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [error, setError] = useState<string | null>(null);

  const load = useCallback(async () => {
    try {
      const result = await videosApi.list(sort, ascending, page, PAGE_SIZE);
      setVideos(result.items);
      setTotal(result.total);
      setError(null);
    } catch (e) {
      setError((e as Error).message);
    }
  }, [sort, ascending, page]);

  useEffect(() => {
    void load();
  }, [load]);

  const refresh = () => {
    void load();
    onUserChanged();
  };

  const selected = videos.find((v) => v.id === selectedId) ?? null;
  const pages = Math.max(1, Math.ceil(total / PAGE_SIZE));

  return (
    <div className="shell">
      <header>
        <h1>Tecflix</h1>
        <QuotaStrip user={user} />
        <div className="who">
          <span>{user.name}</span>
          <button className="link" onClick={onSignOut}>Salir</button>
        </div>
      </header>

      <aside className="reel">
        <div className="sorting">
          <select value={sort} onChange={(e) => { setSort(e.target.value as SortField); setPage(1); }} aria-label="Ordenar por">
            <option value="uploadedAt">Fecha de carga</option>
            <option value="title">Título</option>
            <option value="author">Autor</option>
          </select>
          <button className="link" onClick={() => { setAscending(!ascending); setPage(1); }}>
            {ascending ? 'Ascendente' : 'Descendente'}
          </button>
        </div>

        {error && <p role="alert" className="error">{error}</p>}
        {!error && videos.length === 0 && <p className="empty">Aún no hay videos. Sube el primero desde el panel de abajo.</p>}

        <ul>
          {videos.map((video) => (
            <li key={video.id}>
              <button className={video.id === selectedId ? 'item active' : 'item'} onClick={() => setSelectedId(video.id)}>
                <strong>{video.title}</strong>
                <span>
                  {video.author} · {video.status === 'ready' ? formatDuration(video.durationSeconds) : 'procesando'}
                  {video.visibility === 'private' ? ' · privado' : ''}
                </span>
              </button>
            </li>
          ))}
        </ul>

        <nav className="pager" aria-label="Paginación">
          <button disabled={page <= 1} onClick={() => setPage(page - 1)}>Anterior</button>
          <span>{page} de {pages}</span>
          <button disabled={page >= pages} onClick={() => setPage(page + 1)}>Siguiente</button>
        </nav>

        <UploadForm user={user} onUploaded={refresh} />
      </aside>

      <main className="stage">
        {selected ? (
          <>
            {selected.status === 'ready' ? <Player videoId={selected.id} /> : <p className="empty">Este video todavía se está procesando.</p>}
            <h2>{selected.title}</h2>
            <p className="meta">{selected.topic || 'Sin tema'}{selected.tags.length > 0 && ` · ${selected.tags.join(', ')}`}</p>
            {selected.ownerId === user.id && <VideoEditor user={user} video={selected} onChanged={() => { setSelectedId(null); refresh(); }} />}
          </>
        ) : (
          <p className="empty">Elige un video de la lista para reproducirlo.</p>
        )}
      </main>
    </div>
  );
}
