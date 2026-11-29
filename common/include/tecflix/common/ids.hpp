#pragma once
#include <openssl/rand.h>

#include <string>

namespace tecflix::common {

/// Identificador aleatorio de 128 bits en hexadecimal (seguro para usar en rutas de archivo).
inline std::string randomId() {
    unsigned char bytes[16];
    RAND_bytes(bytes, sizeof(bytes));
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string id;
    id.reserve(32);
    for (unsigned char b : bytes) {
        id.push_back(kDigits[b >> 4]);
        id.push_back(kDigits[b & 0x0F]);
    }
    return id;
}

}  // namespace tecflix::common
