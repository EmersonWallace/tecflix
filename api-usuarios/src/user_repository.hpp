#pragma once
#include <cstdint>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>

#include "btree.hpp"
#include "file_lock.hpp"
#include "tecflix/common/metric_sink.hpp"
#include "user_record.hpp"

namespace tecflix::users {

/// Persistencia de usuarios: registros binarios de tamaño fijo + dos árboles B en disco
///   * users.id.idx    : id               -> desplazamiento en users.dat
///   * users.email.idx : hash64(correo)   -> desplazamiento en users.dat (con sondeo lineal si hay colisión)
class UserRepository {
public:
    UserRepository(const std::string& directory, std::uint64_t quotaBytes, common::MetricSink* sink = nullptr,
                   std::size_t indexCacheCapacity = 128);

    /// Devuelve nullopt si el correo ya está registrado por un usuario activo.
    std::optional<UserRecord> create(const std::string& email, const std::string& name,
                                     const std::string& password);
    std::optional<UserRecord> findById(std::uint64_t id);
    std::optional<UserRecord> findByEmail(const std::string& email);
    std::optional<UserRecord> authenticate(const std::string& email, const std::string& password);

    /// La cuota no es modificable: solo se puede cambiar nombre y contraseña.
    std::optional<UserRecord> updateProfile(std::uint64_t id, const std::optional<std::string>& name,
                                            const std::optional<std::string>& password);
    bool remove(std::uint64_t id);

    /// Reserva espacio si cabe en la cuota; devuelve false si se excedería.
    std::optional<bool> reserveStorage(std::uint64_t id, std::uint64_t bytes);
    bool releaseStorage(std::uint64_t id, std::uint64_t bytes);

    static std::string normalizeEmail(const std::string& email);
    static std::uint64_t emailKey(const std::string& normalizedEmail);

private:
    /// Sección crítica: exclusión entre hilos (mutex) y entre procesos (flock), con los índices
    /// refrescados desde el disco por si otra instancia escribió antes.
    class Section {
    public:
        Section(UserRepository& repository, FileLock::Mode mode);

    private:
        std::lock_guard<std::mutex> mutex_;
        FileLock::Guard file_;
    };

    UserRecord readRecord(std::uint64_t offset);
    void writeRecord(std::uint64_t offset, const UserRecord& record);
    static std::uint64_t offsetOf(std::uint64_t id) { return (id - 1) * sizeof(UserRecord); }
    std::uint64_t recordCount();
    std::optional<std::uint64_t> findEmailOffset(const std::string& email);

    std::mutex mutex_;
    FileLock fileLock_;
    std::fstream data_;
    BTree idIndex_;
    BTree emailIndex_;
    std::uint64_t quotaBytes_;
    common::NullMetricSink nullSink_;
    common::MetricSink* sink_;
};

}  // namespace tecflix::users
