#pragma once
#include <optional>

#include "tecflix/common/instrumented_server.hpp"
#include "tecflix/common/token_signer.hpp"
#include "video_repository.hpp"

namespace tecflix::metadata {

class MetadataRoutes {
public:
    MetadataRoutes(VideoRepository& repository, const common::TokenSigner& signer);
    // Calificador &: los handlers capturan this, así que instalar sobre un temporal no compila.
    void install(common::InstrumentedServer& server) &;

private:
    void listVideos(const httplib::Request& req, httplib::Response& res);
    void createVideo(const httplib::Request& req, httplib::Response& res);
    void getVideo(const httplib::Request& req, httplib::Response& res);
    void updateVideo(const httplib::Request& req, httplib::Response& res);
    void deleteVideo(const httplib::Request& req, httplib::Response& res);

    std::optional<std::uint64_t> authenticated(const httplib::Request& req, httplib::Response& res) const;

    VideoRepository& repository_;
    const common::TokenSigner& signer_;
};

}  // namespace tecflix::metadata
