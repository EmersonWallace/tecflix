#ifdef TECFLIX_WITH_MONGO
#include "mongo_video_repository.hpp"

#include <bsoncxx/json.hpp>
#include <mongocxx/instance.hpp>
#include <mongocxx/options/find.hpp>
#include <mongocxx/pool.hpp>
#include <mongocxx/uri.hpp>

namespace tecflix::metadata {

namespace {

using nlohmann::json;

mongocxx::instance& driverInstance() {
    static mongocxx::instance instance{};
    return instance;
}

bsoncxx::document::value toBson(const json& j) { return bsoncxx::from_json(j.dump()); }

json documentToJson(const bsoncxx::document::view& doc) {
    json j = json::parse(bsoncxx::to_json(doc));
    j["id"] = j.at("_id").get<std::string>();
    j.erase("_id");
    return j;
}

json toDocument(const Video& video) {
    json j = toJson(video);
    j["_id"] = j.at("id");
    j.erase("id");
    return j;
}

std::string sortKey(SortField field) {
    switch (field) {
        case SortField::Title: return "title";
        case SortField::Author: return "author";
        case SortField::UploadedAt: return "uploadedAt";
    }
    return "uploadedAt";
}

}  // namespace

MongoVideoRepository::MongoVideoRepository(const std::string& uri, const std::string& database)
    : pool_((driverInstance(), mongocxx::uri{uri})), database_(database) {
    auto client = pool_.acquire();
    auto videos = (*client)[database_]["videos"];
    videos.create_index(toBson({{"visibility", 1}, {"uploadedAt", -1}}).view());
    videos.create_index(toBson({{"ownerId", 1}}).view());
    videos.create_index(toBson({{"title", 1}}).view());
}

void MongoVideoRepository::insert(const Video& video) {
    auto client = pool_.acquire();
    (*client)[database_]["videos"].insert_one(toBson(toDocument(video)).view());
}

std::optional<Video> MongoVideoRepository::findById(const std::string& id) {
    auto client = pool_.acquire();
    auto doc = (*client)[database_]["videos"].find_one(toBson({{"_id", id}}).view());
    if (!doc) return std::nullopt;
    return videoFromJson(documentToJson(doc->view()));
}

bool MongoVideoRepository::replace(const Video& video) {
    auto client = pool_.acquire();
    auto result = (*client)[database_]["videos"].replace_one(toBson({{"_id", video.id}}).view(),
                                                              toBson(toDocument(video)).view());
    return result && result->matched_count() > 0;
}

bool MongoVideoRepository::remove(const std::string& id) {
    auto client = pool_.acquire();
    auto result = (*client)[database_]["videos"].delete_one(toBson({{"_id", id}}).view());
    return result && result->deleted_count() > 0;
}

VideoPage MongoVideoRepository::list(const ListQuery& query) {
    auto client = pool_.acquire();
    auto videos = (*client)[database_]["videos"];

    const json filter = {{"$or", json::array({json{{"visibility", "public"}}, json{{"ownerId", query.viewerId}}})}};
    mongocxx::options::find options;
    options.sort(toBson({{sortKey(query.sortBy), query.ascending ? 1 : -1}}));  // por valor: el driver lo usa después
    options.skip(static_cast<std::int64_t>((query.page - 1) * query.pageSize));
    options.limit(static_cast<std::int64_t>(query.pageSize));

    VideoPage page;
    const auto filterDoc = toBson(filter);  // vive hasta el final de la función
    page.total = static_cast<std::size_t>(videos.count_documents(filterDoc.view()));
    for (const auto& doc : videos.find(filterDoc.view(), options)) {
        page.items.push_back(videoFromJson(documentToJson(doc)));
    }
    return page;
}

}  // namespace tecflix::metadata
#endif
