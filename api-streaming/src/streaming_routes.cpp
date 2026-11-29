#include "streaming_routes.hpp"

#include <fstream>

namespace tecflix::streaming {

using common::InstrumentedServer;
using nlohmann::json;

namespace {

std::string contentTypeFor(const std::filesystem::path& file) {
    const auto extension = file.extension().string();
    if (extension == ".mpd") return "application/dash+xml";
    if (extension == ".m4s") return "video/iso.segment";
    if (extension == ".mp4") return "video/mp4";
    return "application/octet-stream";
}

}  // namespace

StreamingRoutes::StreamingRoutes(Transcoder& transcoder, AccessGuard& guard, const common::TokenSigner& signer,
                                 std::filesystem::path mediaRoot)
    : transcoder_(transcoder), guard_(guard), signer_(signer), mediaRoot_(std::move(mediaRoot)) {}

void StreamingRoutes::install(InstrumentedServer& server) & {
    server.postStream(R"(/videos/([0-9a-f]{32})/upload)",
                      [this](const auto& req, auto& res, const auto& reader) { upload(req, res, reader); });
    server.get(R"(/stream/([0-9a-f]{32})/([A-Za-z0-9_.\-]+))", [this](const auto& req, auto& res) { stream(req, res); });
    server.del(R"(/videos/([0-9a-f]{32})/files)", [this](const auto& req, auto& res) { deleteFiles(req, res); });
}

std::optional<StreamingRoutes::Caller> StreamingRoutes::authenticate(const httplib::Request& req,
                                                                    httplib::Response& res) const {
    auto token = common::TokenSigner::bearer(req.get_header_value("Authorization"));
    auto userId = token ? signer_.verify(*token) : std::nullopt;
    if (!userId) {
        InstrumentedServer::error(res, 401, "missing or invalid token");
        return std::nullopt;
    }
    return Caller{*userId, *token};
}

// Subida: el cuerpo se escribe a disco por bloques y luego se transcodifica a DASH.
void StreamingRoutes::upload(const httplib::Request& req, httplib::Response& res, const httplib::ContentReader& reader) {
    const auto caller = authenticate(req, res);
    if (!caller) return;
    const std::string videoId = req.matches[1];
    const auto access = guard_.check(videoId, caller->userId, caller->token);
    if (!access || access->ownerId != caller->userId) return InstrumentedServer::error(res, 404, "video not found");

    const auto source = mediaRoot_ / (videoId + ".upload");
    {
        std::ofstream out(source, std::ios::binary | std::ios::trunc);
        reader([&](const char* data, std::size_t length) {
            out.write(data, static_cast<std::streamsize>(length));
            return static_cast<bool>(out);
        });
    }
    try {
        const auto result = transcoder_.transcode(videoId, source);
        std::filesystem::remove(source);  // el original ya no se necesita: se ahorra disco
        json renditions = json::array();
        for (const auto& r : result.renditions) renditions.push_back(r.name);
        InstrumentedServer::json(res, 200, {{"durationSeconds", result.durationSeconds}, {"renditions", renditions}});
    } catch (const std::exception& e) {
        std::filesystem::remove(source);
        InstrumentedServer::error(res, 422, e.what());
    }
}

// Reproducción: manifest.mpd y segmentos, solo si el usuario puede ver el video.
void StreamingRoutes::stream(const httplib::Request& req, httplib::Response& res) {
    const auto caller = authenticate(req, res);
    if (!caller) return;
    const std::string videoId = req.matches[1];
    const std::string fileName = req.matches[2];
    if (fileName.find("..") != std::string::npos) return InstrumentedServer::error(res, 400, "invalid file name");

    const auto access = guard_.check(videoId, caller->userId, caller->token);
    if (!access || !access->canView) return InstrumentedServer::error(res, 404, "video not found");

    const auto file = transcoder_.directoryFor(videoId) / fileName;
    std::ifstream in(file, std::ios::binary);
    if (!in) return InstrumentedServer::error(res, 404, "file not found");
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    res.set_content(std::move(content), contentTypeFor(file));
}

void StreamingRoutes::deleteFiles(const httplib::Request& req, httplib::Response& res) {
    const auto caller = authenticate(req, res);
    if (!caller) return;
    const std::string videoId = req.matches[1];
    const auto access = guard_.check(videoId, caller->userId, caller->token);
    if (!access || access->ownerId != caller->userId) return InstrumentedServer::error(res, 404, "video not found");
    transcoder_.discard(videoId);
    res.status = 204;
}

}  // namespace tecflix::streaming
