#pragma once
#include <mutex>
#include <unordered_map>

#include "video_repository.hpp"

namespace tecflix::metadata {

class InMemoryVideoRepository : public VideoRepository {
public:
    void insert(const Video& video) override;
    std::optional<Video> findById(const std::string& id) override;
    bool replace(const Video& video) override;
    bool remove(const std::string& id) override;
    VideoPage list(const ListQuery& query) override;

private:
    std::mutex mutex_;
    std::unordered_map<std::string, Video> videos_;
};

}  // namespace tecflix::metadata
