#pragma once
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace tecflix::common {

/// Tokens sin estado firmados con HMAC-SHA256: "<userId>.<expira>.<firma>".
/// Al no guardar sesiones en memoria, cualquier réplica del API puede validarlos (clave para la v2.0).
class TokenSigner {
public:
    TokenSigner(std::string secret, std::chrono::seconds ttl);

    std::string issue(std::uint64_t userId) const;
    std::optional<std::uint64_t> verify(const std::string& token) const;

    /// Extrae el token de un encabezado "Authorization: Bearer <token>".
    static std::optional<std::string> bearer(const std::string& authorizationHeader);

private:
    std::string sign(const std::string& payload) const;

    std::string secret_;
    std::chrono::seconds ttl_;
};

}  // namespace tecflix::common
