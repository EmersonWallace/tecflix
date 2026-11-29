#include "access_guard.hpp"

#include <httplib.h>

#include <nlohmann/json.hpp>

namespace tecflix::streaming {

AccessGuard::AccessGuard(std::string metadataBaseUrl, std::chrono::seconds cacheTtl, common::Telemetry& telemetry)
    : baseUrl_(std::move(metadataBaseUrl)), ttl_(cacheTtl), telemetry_(telemetry) {}

std::optional<VideoAccess> AccessGuard::check(const std::string& videoId, std::uint64_t userId,
                                              const std::string& token) {
    const std::string key = videoId + ":" + std::to_string(userId);
    const auto now = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = cache_.find(key);
        if (it != cache_.end() && it->second.expires > now) {
            ++hits_;
            telemetry_.count("access.cache.hit");
            return it->second.access;
        }
    }

    telemetry_.count("access.cache.miss");
    std::optional<VideoAccess> access;
    httplib::Client client(baseUrl_);
    client.set_connection_timeout(2);
    client.set_read_timeout(5);
    httplib::Headers headers = {{"Authorization", "Bearer " + token}};
    telemetry_.injectContext(headers);  // la llamada a metadata queda dentro de la misma traza
    const auto response = client.Get("/videos/" + videoId, headers);
    if (response && response->status == 200) {
        const auto body = nlohmann::json::parse(response->body, nullptr, false);
        if (!body.is_discarded()) access = VideoAccess{body.value("ownerId", std::uint64_t{0}), true};
    }

    // Solo se guarda en caché una respuesta definitiva (200 o 404); un fallo de red no se memoriza.
    if (response && (response->status == 200 || response->status == 404)) {
        std::lock_guard<std::mutex> lock(mutex_);
        cache_[key] = Entry{access, now + ttl_};
    }
    return access;
}

}  // namespace tecflix::streaming
