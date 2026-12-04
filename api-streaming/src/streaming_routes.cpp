#include "streaming_routes.hpp"

#include <chrono>
#include <fstream>
#include <sstream>
#include <vector>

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

/// Validador de caché barato: tamaño + fecha de modificación (los segmentos DASH no cambian una vez escritos).
std::string etagFor(const std::filesystem::path& file, std::uintmax_t size) {
    std::error_code ignored;
    const auto modified = std::filesystem::last_write_time(file, ignored).time_since_epoch().count();
    std::ostringstream etag;
    etag << '"' << std::hex << size << '-' << modified << '"';
    return etag.str();
}

}  // namespace

StreamingRoutes::StreamingRoutes(Transcoder& transcoder, AccessGuard& guard, TranscodeLimiter& limiter,
                                 const common::TokenSigner& signer, std::filesystem::path mediaRoot,
                                 common::MetricSink& sink)
    : transcoder_(transcoder),
      guard_(guard),
      limiter_(limiter),
      sink_(sink),
      signer_(signer),
      mediaRoot_(std::move(mediaRoot)) {}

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

    // Se pide el cupo ANTES de recibir el cuerpo: si el servidor está saturado se rechaza sin gastar disco ni red.
    const auto waitStart = std::chrono::steady_clock::now();
    const auto permit = limiter_.acquire();
    if (!permit) {
        sink_.count("transcode.rejected");
        res.set_header("Retry-After", "10");
        return InstrumentedServer::error(res, 503, "server busy transcoding, retry later");
    }
    const std::chrono::duration<double> waited = std::chrono::steady_clock::now() - waitStart;
    sink_.observe("transcode.queue_wait.seconds", waited.count());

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
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (error) return InstrumentedServer::error(res, 404, "file not found");

    // El manifest se revalida siempre (barato gracias al 304); los segmentos son inmutables y se guardan una hora.
    const std::string etag = etagFor(file, size);
    res.set_header("ETag", etag);
    res.set_header("Cache-Control", file.extension() == ".mpd" ? "private, max-age=0, must-revalidate"
                                                                : "private, max-age=3600, immutable");
    if (req.get_header_value("If-None-Match") == etag) {
        res.status = 304;
        return;
    }

    // El archivo se envía por bloques: la memoria usada no depende del tamaño del segmento.
    auto input = std::make_shared<std::ifstream>(file, std::ios::binary);
    res.set_content_provider(size, contentTypeFor(file),
                             [input](std::size_t offset, std::size_t length, httplib::DataSink& sink) {
                                 constexpr std::size_t kChunk = 64 * 1024;
                                 std::vector<char> buffer(std::min(length, kChunk));
                                 input->clear();
                                 input->seekg(static_cast<std::streamoff>(offset));
                                 input->read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                                 const auto read = static_cast<std::size_t>(input->gcount());
                                 if (read == 0) return false;
                                 return sink.write(buffer.data(), read);
                             });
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
