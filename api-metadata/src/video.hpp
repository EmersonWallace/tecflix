#pragma once
#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace tecflix::metadata {

enum class Visibility { Public, Private };

struct Video {
    std::string id;
    std::uint64_t ownerId = 0;
    std::string author;
    std::string title;
    std::string topic;
    std::vector<std::string> tags;
    double durationSeconds = 0;
    std::int64_t uploadedAt = 0;
    std::uint64_t sizeBytes = 0;
    Visibility visibility = Visibility::Private;
    std::string status = "processing";  // processing | ready | failed

    bool visibleTo(std::uint64_t viewerId) const { return visibility == Visibility::Public || ownerId == viewerId; }
};

inline std::string toString(Visibility v) { return v == Visibility::Public ? "public" : "private"; }
inline Visibility visibilityFrom(const std::string& text) {
    return text == "public" ? Visibility::Public : Visibility::Private;
}

inline nlohmann::json toJson(const Video& v) {
    return {{"id", v.id},
            {"ownerId", v.ownerId},
            {"author", v.author},
            {"title", v.title},
            {"topic", v.topic},
            {"tags", v.tags},
            {"durationSeconds", v.durationSeconds},
            {"uploadedAt", v.uploadedAt},
            {"sizeBytes", v.sizeBytes},
            {"visibility", toString(v.visibility)},
            {"status", v.status}};
}

inline Video videoFromJson(const nlohmann::json& j) {
    Video v;
    v.id = j.value("id", "");
    v.ownerId = j.value("ownerId", std::uint64_t{0});
    v.author = j.value("author", "");
    v.title = j.value("title", "");
    v.topic = j.value("topic", "");
    v.tags = j.value("tags", std::vector<std::string>{});
    v.durationSeconds = j.value("durationSeconds", 0.0);
    v.uploadedAt = j.value("uploadedAt", std::int64_t{0});
    v.sizeBytes = j.value("sizeBytes", std::uint64_t{0});
    v.visibility = visibilityFrom(j.value("visibility", "private"));
    v.status = j.value("status", "processing");
    return v;
}

}  // namespace tecflix::metadata
