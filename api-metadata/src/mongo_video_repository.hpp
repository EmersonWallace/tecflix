#pragma once
#ifdef TECFLIX_WITH_MONGO
#include <mongocxx/client.hpp>
#include <mongocxx/pool.hpp>
#include <mongocxx/collection.hpp>

#include "video_repository.hpp"

namespace tecflix::metadata {

/// Implementación sobre MongoDB. Los documentos usan el id del video como _id y se
/// indexan por (visibility, uploadedAt), (ownerId) y (title) para sostener el ordenamiento paginado.
class MongoVideoRepository : public VideoRepository {
public:
    MongoVideoRepository(const std::string& uri, const std::string& database);

    void insert(const Video& video) override;
    std::optional<Video> findById(const std::string& id) override;
    bool replace(const Video& video) override;
    bool remove(const std::string& id) override;
    VideoPage list(const ListQuery& query) override;

private:
    mongocxx::pool pool_;
    std::string database_;
};

}  // namespace tecflix::metadata
#endif
