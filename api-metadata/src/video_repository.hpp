#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "video.hpp"

namespace tecflix::metadata {

enum class SortField { Title, Author, UploadedAt };

struct ListQuery {
    std::uint64_t viewerId = 0;
    SortField sortBy = SortField::UploadedAt;
    bool ascending = false;
    std::size_t page = 1;      // base 1
    std::size_t pageSize = 12;
};

struct VideoPage {
    std::vector<Video> items;
    std::size_t total = 0;
};

/// Contrato de persistencia. El API depende de esta interfaz (inversión de dependencias),
/// de modo que MongoDB, la memoria o cualquier otro almacén son intercambiables.
class VideoRepository {
public:
    virtual ~VideoRepository() = default;
    virtual void insert(const Video& video) = 0;
    virtual std::optional<Video> findById(const std::string& id) = 0;
    virtual bool replace(const Video& video) = 0;
    virtual bool remove(const std::string& id) = 0;
    /// Videos propios + públicos de otros, ordenados y paginados por el repositorio.
    virtual VideoPage list(const ListQuery& query) = 0;
};

}  // namespace tecflix::metadata
