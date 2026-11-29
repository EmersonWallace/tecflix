import { useCallback, useEffect, useState } from 'react';
import { setToken, usersApi } from './api';
import { AuthForm } from './components/AuthForm';
import { Library } from './components/Library';
import type { User } from './types';

function storedUser(): User | null {
  const raw = sessionStorage.getItem('tecflix.user');
  return raw ? (JSON.parse(raw) as User) : null;
}

export function App() {
  const [user, setUser] = useState<User | null>(storedUser);

  const signIn = (token: string, signedIn: User) => {
    setToken(token);
    sessionStorage.setItem('tecflix.user', JSON.stringify(signedIn));
    setUser(signedIn);
  };

  const signOut = () => {
    setToken(null);
    sessionStorage.removeItem('tecflix.user');
    setUser(null);
  };

  const refreshUser = useCallback(async () => {
    if (!user) return;
    try {
      const fresh = await usersApi.get(user.id);
      sessionStorage.setItem('tecflix.user', JSON.stringify(fresh));
      setUser(fresh);
    } catch {
      signOut(); // token vencido o usuario eliminado
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [user?.id]);

  useEffect(() => {
    void refreshUser();
  }, [refreshUser]);

  return user ? <Library user={user} onUserChanged={refreshUser} onSignOut={signOut} /> : <AuthForm onSignedIn={signIn} />;
}
