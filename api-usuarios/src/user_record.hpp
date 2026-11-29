#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

#include "password_hasher.hpp"

namespace tecflix::users {

constexpr std::size_t kEmailCapacity = 96;
constexpr std::size_t kNameCapacity = 64;

/// Registro de tamaño fijo en users.dat. Al ser de tamaño fijo, el desplazamiento
/// (id - 1) * sizeof(UserRecord) permite actualizar un usuario sin reescribir el archivo.
struct UserRecord {
    std::uint64_t id = 0;
    std::uint64_t quotaBytes = 0;
    std::uint64_t usedBytes = 0;
    std::uint8_t deleted = 0;
    std::uint8_t reserved[7] = {};
    char email[kEmailCapacity] = {};
    char name[kNameCapacity] = {};
    Salt salt{};
    Hash hash{};

    std::string emailText() const { return std::string(email); }
    std::string nameText() const { return std::string(name); }

    template <std::size_t N>
    static void assign(char (&target)[N], std::string_view text) {
        std::memset(target, 0, N);
        std::memcpy(target, text.data(), text.size() < N - 1 ? text.size() : N - 1);
    }
};

}  // namespace tecflix::users
