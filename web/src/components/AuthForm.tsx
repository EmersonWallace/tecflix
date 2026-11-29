import { FormEvent, useState } from 'react';
import { usersApi } from '../api';
import type { User } from '../types';

interface Props {
  onSignedIn: (token: string, user: User) => void;
}

export function AuthForm({ onSignedIn }: Props) {
  const [mode, setMode] = useState<'login' | 'register'>('login');
  const [error, setError] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  const submit = async (event: FormEvent<HTMLFormElement>) => {
    event.preventDefault();
    const form = new FormData(event.currentTarget);
    const email = String(form.get('email'));
    const password = String(form.get('password'));
    setBusy(true);
    setError(null);
    try {
      if (mode === 'register') await usersApi.register(email, String(form.get('name')), password);
      const session = await usersApi.login(email, password);
      onSignedIn(session.token, session.user);
    } catch (e) {
      setError(e instanceof Error ? e.message : 'No se pudo completar la solicitud');
    } finally {
      setBusy(false);
    }
  };

  return (
    <main className="auth">
      <div className="auth-brand">
        <h1>Tecflix</h1>
        <p>Sube tus videos, decide quién los ve y reprodúcelos desde cualquier lugar.</p>
      </div>
      <form className="auth-card" onSubmit={submit}>
        <h2>{mode === 'login' ? 'Entrar a tu biblioteca' : 'Crear tu cuenta'}</h2>
        {mode === 'register' && (
          <label>
            Nombre
            <input name="name" required maxLength={63} autoComplete="name" />
          </label>
        )}
        <label>
          Correo
          <input name="email" type="email" required autoComplete="email" />
        </label>
        <label>
          Contraseña
          <input name="password" type="password" required minLength={8} autoComplete={mode === 'login' ? 'current-password' : 'new-password'} />
        </label>
        {error && <p role="alert" className="error">{error}</p>}
        <button className="primary" disabled={busy}>{mode === 'login' ? 'Entrar' : 'Crear cuenta'}</button>
        <button type="button" className="link" onClick={() => setMode(mode === 'login' ? 'register' : 'login')}>
          {mode === 'login' ? 'No tengo cuenta' : 'Ya tengo cuenta'}
        </button>
      </form>
    </main>
  );
}
