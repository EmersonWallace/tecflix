#pragma once
#include <string>

namespace tecflix::users {

/// Bloqueo de archivo entre procesos (flock). Permite que varias instancias del API compartan
/// el mismo directorio de datos: lecturas con bloqueo compartido, escrituras con bloqueo exclusivo.
/// Requiere un sistema de archivos con flock (disco local, NFSv4, GlusterFS, CephFS...).
class FileLock {
public:
    enum class Mode { Shared, Exclusive };

    explicit FileLock(const std::string& path);
    ~FileLock();
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;

    class Guard {
    public:
        Guard(Guard&& other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
        Guard& operator=(Guard&&) = delete;
        ~Guard();

    private:
        friend class FileLock;
        explicit Guard(int fd) : fd_(fd) {}
        int fd_;
    };

    /// Bloquea hasta obtener el candado; se libera al destruirse el Guard.
    Guard acquire(Mode mode);

private:
    int fd_;
};

}  // namespace tecflix::users
