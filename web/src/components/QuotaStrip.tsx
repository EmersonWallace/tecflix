import { formatBytes } from '../format';
import type { User } from '../types';

const FRAMES = 24;

/** La cuota se dibuja como un rollo de película: cada fotograma iluminado es una fracción usada. */
export function QuotaStrip({ user }: { user: User }) {
  const ratio = user.quotaBytes === 0 ? 1 : user.usedBytes / user.quotaBytes;
  const lit = Math.min(FRAMES, Math.ceil(ratio * FRAMES));
  return (
    <div className="quota" role="img" aria-label={`Espacio usado: ${formatBytes(user.usedBytes)} de ${formatBytes(user.quotaBytes)}`}>
      <div className="strip">
        {Array.from({ length: FRAMES }, (_, i) => (
          <span key={i} className={i < lit ? 'frame lit' : 'frame'} />
        ))}
      </div>
      <small>
        {formatBytes(user.usedBytes)} de {formatBytes(user.quotaBytes)}
      </small>
    </div>
  );
}
