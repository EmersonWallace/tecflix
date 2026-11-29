import shaka from 'shaka-player';
import { useEffect, useRef, useState } from 'react';
import { getToken, streamingApi } from '../api';

export function Player({ videoId }: { videoId: string }) {
  const videoRef = useRef<HTMLVideoElement>(null);
  const [error, setError] = useState<string | null>(null);

  useEffect(() => {
    shaka.polyfill.installAll();
    if (!shaka.Player.isBrowserSupported() || !videoRef.current) {
      setError('Este navegador no soporta la reproducción DASH.');
      return;
    }
    const player = new shaka.Player();
    let cancelled = false;

    (async () => {
      await player.attach(videoRef.current!);
      // Cada petición de manifest y segmento viaja con el token: el API de streaming valida el acceso.
      player.getNetworkingEngine()!.registerRequestFilter((_type, request) => {
        request.headers['Authorization'] = `Bearer ${getToken() ?? ''}`;
      });
      setError(null);
      await player.load(streamingApi.manifestUrl(videoId));
    })().catch((e) => {
      if (!cancelled) setError(`No se pudo reproducir el video (código ${e?.code ?? '?'}).`);
    });

    return () => {
      cancelled = true;
      void player.destroy();
    };
  }, [videoId]);

  return (
    <div className="player">
      <video ref={videoRef} controls autoPlay />
      {error && <p role="alert" className="error">{error}</p>}
    </div>
  );
}
