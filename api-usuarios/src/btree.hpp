#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "page_file.hpp"

namespace tecflix::users {

/// Árbol B en disco que asocia una clave de 64 bits con un valor de 64 bits
/// (en este servicio: clave de búsqueda -> desplazamiento del registro en users.dat).
class BTree {
public:
    explicit BTree(const std::string& path, std::size_t cacheCapacity = 128, common::MetricSink* sink = nullptr);

    std::optional<std::uint64_t> find(std::uint64_t key);

    /// Inserta la clave o, si ya existe, reemplaza su valor.
    void upsert(std::uint64_t key, std::uint64_t value);

    std::uint64_t size() const { return pages_.entries(); }

    /// Sincroniza con el disco antes de operar cuando varias instancias comparten el archivo.
    void refresh() { pages_.refresh(); }
    const PageFile& pages() const { return pages_; }

private:
    void splitChild(PageId parentId, Node& parent, int index);
    void insertNonFull(PageId id, Node node, std::uint64_t key, std::uint64_t value);

    PageFile pages_;
};

}  // namespace tecflix::users
