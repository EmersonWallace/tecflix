#pragma once
#include <fstream>
#include <list>
#include <string>
#include <unordered_map>

#include "btree_node.hpp"
#include "tecflix/common/metric_sink.hpp"

namespace tecflix::users {

/// Archivo paginado con una caché LRU de lectura. Escribe de forma inmediata (write-through),
/// así un cierre inesperado del proceso no pierde nodos ya confirmados.
class PageFile {
public:
    explicit PageFile(const std::string& path, std::size_t cacheCapacity = 128,
                      common::MetricSink* sink = nullptr);
    ~PageFile();
    PageFile(const PageFile&) = delete;
    PageFile& operator=(const PageFile&) = delete;

    Node read(PageId id);
    void write(PageId id, const Node& node);
    PageId allocate();

    /// Vuelca a disco las escrituras pendientes. Las páginas se escriben sin flush individual (escritura diferida)
    /// y el árbol llama a sync() una sola vez al terminar cada operación.
    void sync();

    PageId root() const { return header_.root; }
    void setRoot(PageId id);
    std::uint64_t entries() const { return header_.entries; }
    void setEntries(std::uint64_t entries);

    std::uint64_t cacheHits() const { return hits_; }
    std::uint64_t cacheMisses() const { return misses_; }

private:
    struct Header {
        char magic[8];
        std::uint64_t root;
        std::uint64_t pageCount;
        std::uint64_t entries;
        std::uint8_t padding[kPageSize - 32];
    };
    static_assert(sizeof(Header) == kPageSize);

    void flushHeader();
    void remember(PageId id, const Node& node);

    std::fstream file_;
    bool streamDirty_ = false;
    bool headerDirty_ = false;
    Header header_{};
    std::size_t capacity_;
    common::NullMetricSink nullSink_;
    common::MetricSink* sink_;
    std::list<PageId> lru_;
    std::unordered_map<PageId, std::pair<Node, std::list<PageId>::iterator>> cache_;
    std::uint64_t hits_ = 0;
    std::uint64_t misses_ = 0;
};

}  // namespace tecflix::users
