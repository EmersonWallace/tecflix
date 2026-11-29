#include "password_hasher.hpp"

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

#include <stdexcept>

namespace tecflix::users {

namespace {
constexpr int kIterations = 120'000;
}

Salt PasswordHasher::randomSalt() {
    Salt salt{};
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1) {
        throw std::runtime_error("no se pudo generar la sal");
    }
    return salt;
}

Hash PasswordHasher::derive(const std::string& password, const Salt& salt) {
    Hash hash{};
    const int ok = PKCS5_PBKDF2_HMAC(password.data(), static_cast<int>(password.size()), salt.data(),
                                     static_cast<int>(salt.size()), kIterations, EVP_sha256(),
                                     static_cast<int>(hash.size()), hash.data());
    if (ok != 1) throw std::runtime_error("falló PBKDF2");
    return hash;
}

bool PasswordHasher::verify(const std::string& password, const Salt& salt, const Hash& expected) {
    const Hash actual = derive(password, salt);
    return CRYPTO_memcmp(actual.data(), expected.data(), actual.size()) == 0;
}

}  // namespace tecflix::users
