#include "user_repository.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <stdexcept>

namespace tecflix::users {

namespace {

std::fstream openDataFile(const std::string& path) {
    if (!std::filesystem::exists(path)) std::ofstream create(path, std::ios::binary);
    std::fstream file;
    file.rdbuf()->pubsetbuf(nullptr, 0);  // sin búfer propio: otras instancias escriben en el mismo archivo
    file.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file) throw std::runtime_error("no se pudo abrir " + path);
    return file;
}

}  // namespace

UserRepository::UserRepository(const std::string& directory, std::uint64_t quotaBytes, common::MetricSink* sink,
                               std::size_t indexCacheCapacity)
    : fileLock_((std::filesystem::create_directories(directory), directory + "/users.lock")),
      data_(openDataFile(directory + "/users.dat")),
      idIndex_(directory + "/users.id.idx", indexCacheCapacity, sink),
      emailIndex_(directory + "/users.email.idx", indexCacheCapacity, sink),
      quotaBytes_(quotaBytes),
      sink_(sink != nullptr ? sink : &nullSink_) {}

UserRepository::Section::Section(UserRepository& repository, FileLock::Mode mode)
    : mutex_(repository.mutex_), file_(repository.fileLock_.acquire(mode)) {
    repository.idIndex_.refresh();
    repository.emailIndex_.refresh();
}

std::string UserRepository::normalizeEmail(const std::string& email) {
    std::string out = email;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return std::tolower(c); });
    return out;
}

std::uint64_t UserRepository::emailKey(const std::string& normalizedEmail) {
    std::uint64_t hash = 14695981039346656037ULL;  // FNV-1a de 64 bits
    for (unsigned char c : normalizedEmail) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    return hash;
}

UserRecord UserRepository::readRecord(std::uint64_t offset) {
    UserRecord record;
    data_.clear();
    data_.seekg(static_cast<std::streamoff>(offset));
    data_.read(reinterpret_cast<char*>(&record), sizeof(record));
    if (!data_) throw std::runtime_error("error leyendo users.dat");
    return record;
}

void UserRepository::writeRecord(std::uint64_t offset, const UserRecord& record) {
    data_.clear();
    data_.seekp(static_cast<std::streamoff>(offset));
    data_.write(reinterpret_cast<const char*>(&record), sizeof(record));
    data_.flush();
}

std::uint64_t UserRepository::recordCount() {
    data_.clear();
    data_.seekg(0, std::ios::end);
    return static_cast<std::uint64_t>(data_.tellg()) / sizeof(UserRecord);
}

std::optional<std::uint64_t> UserRepository::findEmailOffset(const std::string& email) {
    std::uint64_t key = emailKey(email);
    while (auto offset = emailIndex_.find(key)) {
        const UserRecord record = readRecord(*offset);
        if (record.emailText() == email) return record.deleted ? std::nullopt : offset;
        ++key;  // colisión de hash: sondeo lineal
    }
    return std::nullopt;
}

std::optional<UserRecord> UserRepository::create(const std::string& rawEmail, const std::string& name,
                                                 const std::string& password) {
    const std::string email = normalizeEmail(rawEmail);
    // PBKDF2 es lo más caro de un registro (decenas de ms). Se calcula ANTES de tomar el lock para no
    // bloquear lecturas y otros registros mientras tanto; si el correo resulta duplicado se descarta.
    const Salt salt = PasswordHasher::randomSalt();
    const Hash hash = PasswordHasher::derive(password, salt);

    Section section(*this, FileLock::Mode::Exclusive);

    std::uint64_t key = emailKey(email);
    while (auto offset = emailIndex_.find(key)) {
        const UserRecord existing = readRecord(*offset);
        if (existing.emailText() == email) {
            if (!existing.deleted) return std::nullopt;  // correo en uso
            break;                                       // correo de un usuario eliminado: se reutiliza la clave
        }
        ++key;
    }

    UserRecord record;
    record.id = recordCount() + 1;
    record.quotaBytes = quotaBytes_;
    UserRecord::assign(record.email, email);
    UserRecord::assign(record.name, name);
    record.salt = salt;
    record.hash = hash;

    const std::uint64_t offset = offsetOf(record.id);
    writeRecord(offset, record);
    idIndex_.upsert(record.id, offset);
    emailIndex_.upsert(key, offset);
    return record;
}

std::optional<UserRecord> UserRepository::findById(std::uint64_t id) {
    Section section(*this, FileLock::Mode::Shared);
    const auto offset = idIndex_.find(id);
    if (!offset) return std::nullopt;
    UserRecord record = readRecord(*offset);
    if (record.deleted) return std::nullopt;
    return record;
}

std::optional<UserRecord> UserRepository::findByEmail(const std::string& rawEmail) {
    Section section(*this, FileLock::Mode::Shared);
    const auto offset = findEmailOffset(normalizeEmail(rawEmail));
    if (!offset) return std::nullopt;
    return readRecord(*offset);
}

std::optional<UserRecord> UserRepository::authenticate(const std::string& email, const std::string& password) {
    auto user = findByEmail(email);
    if (!user) return std::nullopt;
    const auto start = std::chrono::steady_clock::now();
    const bool valid = PasswordHasher::verify(password, user->salt, user->hash);
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    sink_->observe("user.password_verify.seconds", elapsed.count());
    if (!valid) return std::nullopt;
    return user;
}

std::optional<UserRecord> UserRepository::updateProfile(std::uint64_t id, const std::optional<std::string>& name,
                                                        const std::optional<std::string>& password) {
    Salt salt{};
    Hash hash{};
    if (password) {  // mismo criterio: la derivación costosa ocurre fuera del lock
        salt = PasswordHasher::randomSalt();
        hash = PasswordHasher::derive(*password, salt);
    }
    Section section(*this, FileLock::Mode::Exclusive);
    const auto offset = idIndex_.find(id);
    if (!offset) return std::nullopt;
    UserRecord record = readRecord(*offset);
    if (record.deleted) return std::nullopt;
    if (name) UserRecord::assign(record.name, *name);
    if (password) {
        record.salt = salt;
        record.hash = hash;
    }
    writeRecord(*offset, record);
    return record;
}

bool UserRepository::remove(std::uint64_t id) {
    Section section(*this, FileLock::Mode::Exclusive);
    const auto offset = idIndex_.find(id);
    if (!offset) return false;
    UserRecord record = readRecord(*offset);
    if (record.deleted) return false;
    record.deleted = 1;  // baja lógica: el índice sigue apuntando al registro marcado
    writeRecord(*offset, record);
    return true;
}

std::optional<bool> UserRepository::reserveStorage(std::uint64_t id, std::uint64_t bytes) {
    Section section(*this, FileLock::Mode::Exclusive);
    const auto offset = idIndex_.find(id);
    if (!offset) return std::nullopt;
    UserRecord record = readRecord(*offset);
    if (record.deleted) return std::nullopt;
    if (bytes > record.quotaBytes - record.usedBytes) return false;
    record.usedBytes += bytes;
    writeRecord(*offset, record);
    return true;
}

bool UserRepository::releaseStorage(std::uint64_t id, std::uint64_t bytes) {
    Section section(*this, FileLock::Mode::Exclusive);
    const auto offset = idIndex_.find(id);
    if (!offset) return false;
    UserRecord record = readRecord(*offset);
    if (record.deleted) return false;
    record.usedBytes -= std::min(bytes, record.usedBytes);
    writeRecord(*offset, record);
    return true;
}

}  // namespace tecflix::users
