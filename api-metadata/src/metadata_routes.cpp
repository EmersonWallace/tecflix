#include "metadata_routes.hpp"

#include <algorithm>
#include <ctime>

#include "tecflix/common/ids.hpp"

namespace tecflix::metadata {

using common::InstrumentedServer;
using nlohmann::json;

namespace {

SortField parseSort(const std::string& text) {
    if (text == "title") return SortField::Title;
    if (text == "author") return SortField::Author;
    return SortField::UploadedAt;
}

std::size_t parsePositive(const std::string& text, std::size_t fallback, std::size_t maximum) {
    try {
        const auto value = static_cast<std::size_t>(std::stoul(text));
        return value == 0 ? fallback : std::min(value, maximum);
    } catch (const std::exception&) {
        return fallback;
    }
}

/// Aplica los campos editables de un cuerpo JSON sobre un video existente.
void applyEditableFields(Video& video, const json& body) {
    if (body.contains("title")) video.title = body.at("title").get<std::string>();
    if (body.contains("topic")) video.topic = body.at("topic").get<std::string>();
    if (body.contains("tags")) video.tags = body.at("tags").get<std::vector<std::string>>();
    if (body.contains("visibility")) video.visibility = visibilityFrom(body.at("visibility").get<std::string>());
}

}  // namespace

MetadataRoutes::MetadataRoutes(VideoRepository& repository, const common::TokenSigner& signer)
    : repository_(repository), signer_(signer) {}

void MetadataRoutes::install(InstrumentedServer& server) & {
    server.get("/videos", [this](const auto& req, auto& res) { listVideos(req, res); });
    server.post("/videos", [this](const auto& req, auto& res) { createVideo(req, res); });
    server.get(R"(/videos/([0-9a-f]{32}))", [this](const auto& req, auto& res) { getVideo(req, res); });
    server.put(R"(/videos/([0-9a-f]{32}))", [this](const auto& req, auto& res) { updateVideo(req, res); });
    server.del(R"(/videos/([0-9a-f]{32}))", [this](const auto& req, auto& res) { deleteVideo(req, res); });
}

std::optional<std::uint64_t> MetadataRoutes::authenticated(const httplib::Request& req, httplib::Response& res) const {
    const auto token = common::TokenSigner::bearer(req.get_header_value("Authorization"));
    const auto userId = token ? signer_.verify(*token) : std::nullopt;
    if (!userId) InstrumentedServer::error(res, 401, "missing or invalid token");
    return userId;
}

void MetadataRoutes::listVideos(const httplib::Request& req, httplib::Response& res) {
    const auto viewer = authenticated(req, res);
    if (!viewer) return;
    ListQuery query;
    query.viewerId = *viewer;
    query.sortBy = parseSort(req.get_param_value("sort"));
    query.ascending = req.get_param_value("order") == "asc";
    query.page = parsePositive(req.get_param_value("page"), 1, 1'000'000);
    query.pageSize = parsePositive(req.get_param_value("pageSize"), 12, 50);

    const auto page = repository_.list(query);
    json items = json::array();
    for (const auto& video : page.items) items.push_back(toJson(video));
    InstrumentedServer::json(res, 200, {{"items", items}, {"total", page.total}, {"page", query.page}, {"pageSize", query.pageSize}});
}

void MetadataRoutes::createVideo(const httplib::Request& req, httplib::Response& res) {
    const auto owner = authenticated(req, res);
    if (!owner) return;
    const auto body = json::parse(req.body);
    if (body.value("title", "").empty()) return InstrumentedServer::error(res, 400, "title is required");

    Video video;
    video.id = common::randomId();
    video.ownerId = *owner;
    video.author = body.value("author", "");
    video.sizeBytes = body.value("sizeBytes", std::uint64_t{0});
    video.uploadedAt = static_cast<std::int64_t>(std::time(nullptr));
    applyEditableFields(video, body);
    repository_.insert(video);
    InstrumentedServer::json(res, 201, toJson(video));
}

void MetadataRoutes::getVideo(const httplib::Request& req, httplib::Response& res) {
    const auto viewer = authenticated(req, res);
    if (!viewer) return;
    const auto video = repository_.findById(req.matches[1]);
    // Un video privado ajeno se responde como inexistente para no revelar su existencia.
    if (!video || !video->visibleTo(*viewer)) return InstrumentedServer::error(res, 404, "video not found");
    InstrumentedServer::json(res, 200, toJson(*video));
}

void MetadataRoutes::updateVideo(const httplib::Request& req, httplib::Response& res) {
    const auto user = authenticated(req, res);
    if (!user) return;
    auto video = repository_.findById(req.matches[1]);
    if (!video || video->ownerId != *user) return InstrumentedServer::error(res, 404, "video not found");
    const auto body = json::parse(req.body);
    applyEditableFields(*video, body);
    // El estado y la duración los reporta el flujo de subida tras transcodificar.
    if (body.contains("durationSeconds")) video->durationSeconds = body.at("durationSeconds").get<double>();
    if (body.contains("status")) video->status = body.at("status").get<std::string>();
    repository_.replace(*video);
    InstrumentedServer::json(res, 200, toJson(*video));
}

void MetadataRoutes::deleteVideo(const httplib::Request& req, httplib::Response& res) {
    const auto user = authenticated(req, res);
    if (!user) return;
    const auto video = repository_.findById(req.matches[1]);
    if (!video || video->ownerId != *user) return InstrumentedServer::error(res, 404, "video not found");
    repository_.remove(video->id);
    InstrumentedServer::json(res, 200, {{"id", video->id}, {"sizeBytes", video->sizeBytes}});
}

}  // namespace tecflix::metadata
