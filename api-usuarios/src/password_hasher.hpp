#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace tecflix::users {

constexpr std::size_t kSaltSize = 16;
constexpr std::size_t kHashSize = 32;
using Salt = std::array<std::uint8_t, kSaltSize>;
using Hash = std::array<std::uint8_t, kHashSize>;

/// PBKDF2-HMAC-SHA256 con sal aleatoria por usuario; nunca se guarda la contraseña en claro.
class PasswordHasher {
public:
    static Salt randomSalt();
    static Hash derive(const std::string& password, const Salt& salt);
    static bool verify(const std::string& password, const Salt& salt, const Hash& expected);
};

}  // namespace tecflix::users
