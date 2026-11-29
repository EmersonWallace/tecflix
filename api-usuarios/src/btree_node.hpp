#pragma once
#include <cstddef>
#include <cstdint>

namespace tecflix::users {

using PageId = std::uint64_t;

constexpr std::size_t kPageSize = 1024;
constexpr int kMinDegree = 16;                // t: cada nodo (salvo la raíz) tiene entre t-1 y 2t-1 claves
constexpr int kMaxKeys = 2 * kMinDegree - 1;  // 31
constexpr PageId kNoPage = 0;                 // la página 0 es el encabezado del archivo, nunca un nodo

/// Nodo del árbol B tal como se guarda en disco: exactamente una página de 1 KiB.
struct Node {
    std::uint16_t count = 0;
    std::uint8_t leaf = 1;
    std::uint8_t reserved[5] = {};
    std::uint64_t keys[kMaxKeys] = {};
    std::uint64_t values[kMaxKeys] = {};
    std::uint64_t children[kMaxKeys + 1] = {};
    std::uint8_t padding[kPageSize - 8 - 8 * kMaxKeys * 2 - 8 * (kMaxKeys + 1)] = {};
};
static_assert(sizeof(Node) == kPageSize, "Node debe ocupar exactamente una página");

}  // namespace tecflix::users
