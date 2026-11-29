#include "page_file.hpp"

#include <cstring>
#include <filesystem>
#include <stdexcept>

namespace tecflix::users {

namespace {
constexpr char kMagic[8] = {'T', 'F', 'X', 'B', 'T', 'R', '0', '1'};
}

PageFile::PageFile(const std::string& path, std::size_t cacheCapacity, common::MetricSink* sink)
    : capacity_(cacheCapacity), sink_(sink != nullptr ? sink : &nullSink_) {
    const bool exists = std::filesystem::exists(path) && std::filesystem::file_size(path) >= kPageSize;
    if (!exists) {
        std::ofstream create(path, std::ios::binary | std::ios::trunc);  // crea el archivo vacío
    }
    file_.rdbuf()->pubsetbuf(nullptr, 0);  // sin búfer propio: cada lectura ve lo que otras instancias escribieron
    file_.open(path, std::ios::in | std::ios::out | std::ios::binary);
    if (!file_) throw std::runtime_error("no se pudo abrir el índice: " + path);

    if (exists) {
        file_.seekg(0);
        file_.read(reinterpret_cast<char*>(&header_), sizeof(header_));
        if (std::memcmp(header_.magic, kMagic, sizeof(kMagic)) != 0) {
            throw std::runtime_error("archivo de índice inválido: " + path);
        }
    } else {
        std::memcpy(header_.magic, kMagic, sizeof(kMagic));
        header_.root = kNoPage;
        header_.pageCount = 1;
        header_.entries = 0;
        flushHeader();
    }
}

void PageFile::flushHeader() {
    file_.seekp(0);
    file_.write(reinterpret_cast<const char*>(&header_), sizeof(header_));
    file_.flush();
}

void PageFile::remember(PageId id, const Node& node) {
    auto it = cache_.find(id);
    if (it != cache_.end()) {
        lru_.erase(it->second.second);
        cache_.erase(it);
    }
    lru_.push_front(id);
    cache_.emplace(id, std::make_pair(node, lru_.begin()));
    if (cache_.size() > capacity_) {
        cache_.erase(lru_.back());
        lru_.pop_back();
    }
}

Node PageFile::read(PageId id) {
    if (id == kNoPage || id >= header_.pageCount) throw std::out_of_range("página inexistente");
    auto it = cache_.find(id);
    if (it != cache_.end()) {
        ++hits_;
        sink_->count("btree.cache.hit");
        lru_.splice(lru_.begin(), lru_, it->second.second);
        return it->second.first;
    }
    ++misses_;
    sink_->count("btree.cache.miss");
    Node node;
    file_.seekg(static_cast<std::streamoff>(id * kPageSize));
    file_.read(reinterpret_cast<char*>(&node), sizeof(node));
    if (!file_) {
        file_.clear();
        throw std::runtime_error("error leyendo página del índice");
    }
    remember(id, node);
    return node;
}

void PageFile::write(PageId id, const Node& node) {
    file_.seekp(static_cast<std::streamoff>(id * kPageSize));
    file_.write(reinterpret_cast<const char*>(&node), sizeof(node));
    file_.flush();
    remember(id, node);
}

void PageFile::refresh() {
    Header onDisk{};
    file_.clear();
    file_.seekg(0);
    file_.read(reinterpret_cast<char*>(&onDisk), sizeof(onDisk));
    if (!file_) throw std::runtime_error("error leyendo el encabezado del índice");
    if (onDisk.generation != header_.generation || onDisk.pageCount != header_.pageCount) {
        header_ = onDisk;
        cache_.clear();
        lru_.clear();
    }
}

void PageFile::commit() {
    ++header_.generation;
    flushHeader();
}

PageId PageFile::allocate() {
    const PageId id = header_.pageCount++;
    flushHeader();
    return id;
}

void PageFile::setRoot(PageId id) {
    header_.root = id;
    flushHeader();
}

void PageFile::setEntries(std::uint64_t entries) {
    header_.entries = entries;
    flushHeader();
}

}  // namespace tecflix::users
