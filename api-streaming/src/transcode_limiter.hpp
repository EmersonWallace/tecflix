#pragma once
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <optional>

namespace tecflix::streaming {

/// Limita cuántas transcodificaciones corren a la vez y cuántas pueden esperar su turno.
/// FFmpeg satura la CPU: sin límite, N subidas simultáneas hacen que todas tarden N veces más
/// y que el resto del API (reproducción incluida) se degrade. Con límite, el exceso se rechaza rápido (503).
class TranscodeLimiter {
public:
    TranscodeLimiter(std::size_t maxRunning, std::size_t maxWaiting);

    /// Cupo reservado; se libera al destruirse.
    class Permit {
    public:
        Permit(Permit&& other) noexcept : owner_(other.owner_) { other.owner_ = nullptr; }
        Permit(const Permit&) = delete;
        Permit& operator=(const Permit&) = delete;
        Permit& operator=(Permit&&) = delete;
        ~Permit();

    private:
        friend class TranscodeLimiter;
        explicit Permit(TranscodeLimiter* owner) : owner_(owner) {}
        TranscodeLimiter* owner_;
    };

    /// Espera su turno si hay lugar en la cola; devuelve nullopt si la cola está llena.
    std::optional<Permit> acquire();

    std::size_t running() const;
    std::size_t waiting() const;

private:
    void release();

    std::size_t maxRunning_;
    std::size_t maxWaiting_;
    mutable std::mutex mutex_;
    std::condition_variable available_;
    std::size_t running_ = 0;
    std::size_t waiting_ = 0;
};

}  // namespace tecflix::streaming
