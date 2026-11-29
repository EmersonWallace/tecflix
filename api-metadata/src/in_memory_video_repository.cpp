#include "in_memory_video_repository.hpp"

#include <algorithm>

namespace tecflix::metadata {

void InMemoryVideoRepository::insert(const Video& video) {
    std::lock_guard<std::mutex> lock(mutex_);
    videos_[video.id] = video;
}

std::optional<Video> InMemoryVideoRepository::findById(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = videos_.find(id);
    if (it == videos_.end()) return std::nullopt;
    return it->second;
}

bool InMemoryVideoRepository::replace(const Video& video) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = videos_.find(video.id);
    if (it == videos_.end()) return false;
    it->second = video;
    return true;
}

bool InMemoryVideoRepository::remove(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    return videos_.erase(id) > 0;
}

VideoPage InMemoryVideoRepository::list(const ListQuery& query) {
    std::vector<Video> visible;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& [id, video] : videos_) {
            if (video.visibleTo(query.viewerId)) visible.push_back(video);
        }
    }
    auto key = [&](const Video& a, const Video& b) {
        switch (query.sortBy) {
            case SortField::Title: return a.title < b.title;
            case SortField::Author: return a.author < b.author;
            case SortField::UploadedAt: return a.uploadedAt < b.uploadedAt;
        }
        return false;
    };
    std::sort(visible.begin(), visible.end(), [&](const Video& a, const Video& b) {
        return query.ascending ? key(a, b) : key(b, a);
    });

    VideoPage page;
    page.total = visible.size();
    const std::size_t start = (query.page - 1) * query.pageSize;
    if (start < visible.size()) {
        const std::size_t end = std::min(visible.size(), start + query.pageSize);
        page.items.assign(visible.begin() + static_cast<std::ptrdiff_t>(start),
                          visible.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return page;
}

}  // namespace tecflix::metadata
