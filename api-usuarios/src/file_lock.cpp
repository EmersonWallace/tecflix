#include "file_lock.hpp"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <cerrno>
#include <stdexcept>

namespace tecflix::users {

FileLock::FileLock(const std::string& path) : fd_(::open(path.c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644)) {
    if (fd_ < 0) throw std::runtime_error("no se pudo abrir el archivo de bloqueo: " + path);
}

FileLock::~FileLock() {
    if (fd_ >= 0) ::close(fd_);
}

FileLock::Guard FileLock::acquire(Mode mode) {
    const int operation = mode == Mode::Exclusive ? LOCK_EX : LOCK_SH;
    while (::flock(fd_, operation) != 0) {
        if (errno != EINTR) throw std::runtime_error("flock falló");
    }
    return Guard(fd_);
}

FileLock::Guard::~Guard() {
    if (fd_ >= 0) ::flock(fd_, LOCK_UN);
}

}  // namespace tecflix::users
