#pragma once
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

#include "connection_pool.hpp"
#include "tecflix/common/telemetry.hpp"

namespace tecflix::streaming {

struct VideoAccess {
    std::uint64_t ownerId = 0;
    bool canView = false;
};

/// Pregunta al API de metadata si el token del usuario puede ver un video.
/// Cada reproducción pide decenas de segmentos: el veredicto se guarda en caché unos segundos
/// para no convertir al API de metadata en un cuello de botella.
class AccessGuard {
public:
    AccessGuard(std::string metadataBaseUrl, std::chrono::seconds cacheTtl, common::Telemetry& telemetry);

    std::optional<VideoAccess> check(const std::string& videoId, std::uint64_t userId, const std::string& token);
    std::uint64_t cacheHits() const { return hits_; }

private:
    struct Entry {
        std::optional<VideoAccess> access;
        std::chrono::steady_clock::time_point expires;
    };

    ConnectionPool connections_;
    std::chrono::seconds ttl_;
    common::Telemetry& telemetry_;
    std::mutex mutex_;
    std::unordered_map<std::string, Entry> cache_;
    std::uint64_t hits_ = 0;
};

}  // namespace tecflix::streaming
