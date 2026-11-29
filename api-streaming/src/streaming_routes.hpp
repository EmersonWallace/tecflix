#pragma once
#include <filesystem>
#include <optional>

#include "access_guard.hpp"
#include "tecflix/common/instrumented_server.hpp"
#include "tecflix/common/token_signer.hpp"
#include "transcoder.hpp"

namespace tecflix::streaming {

class StreamingRoutes {
public:
    StreamingRoutes(Transcoder& transcoder, AccessGuard& guard, const common::TokenSigner& signer,
                    std::filesystem::path mediaRoot);
    // Calificador &: los handlers capturan this, así que instalar sobre un temporal no compila.
    void install(common::InstrumentedServer& server) &;

private:
    struct Caller {
        std::uint64_t userId;
        std::string token;
    };

    void upload(const httplib::Request& req, httplib::Response& res, const httplib::ContentReader& reader);
    void stream(const httplib::Request& req, httplib::Response& res);
    void deleteFiles(const httplib::Request& req, httplib::Response& res);
    std::optional<Caller> authenticate(const httplib::Request& req, httplib::Response& res) const;

    Transcoder& transcoder_;
    AccessGuard& guard_;
    const common::TokenSigner& signer_;
    std::filesystem::path mediaRoot_;
};

}  // namespace tecflix::streaming
