#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>

#include "access_guard.hpp"
#include "process_runner.hpp"
#include "streaming_routes.hpp"
#include "transcode_limiter.hpp"
#include "tecflix/common/test_server.hpp"

using nlohmann::json;
using namespace tecflix;
using namespace tecflix::streaming;

namespace {

constexpr const char* kVideoId = "0123456789abcdef0123456789abcdef";

/// Falso API de metadata: el video pertenece al usuario 1 y es privado.
struct FakeMetadata {
    FakeMetadata() : server(telemetry) {
        server.get(R"(/videos/([0-9a-f]{32}))", [this](const httplib::Request& req, httplib::Response& res) {
            ++calls;
            const auto token = common::TokenSigner::bearer(req.get_header_value("Authorization"));
            const auto user = token ? signer.verify(*token) : std::nullopt;
            if (!user || *user != 1) return common::InstrumentedServer::error(res, 404, "video not found");
            common::InstrumentedServer::json(res, 200, {{"ownerId", 1}});
        });
        running = std::make_unique<common::RunningServer>(server);
    }
    common::Telemetry telemetry{"fake-metadata", ""};
    common::TokenSigner signer{"secreto", std::chrono::seconds(60)};
    common::InstrumentedServer server;
    std::atomic<int> calls{0};
    std::unique_ptr<common::RunningServer> running;
};

struct Fixture {
    Fixture(const std::string& name, std::chrono::seconds cacheTtl = std::chrono::seconds(30))
        : root(std::filesystem::temp_directory_path() / ("tecflix_stream_" + name)),
          transcoder((std::filesystem::remove_all(root), root), &telemetry),
          guard(metadata.running->url(), cacheTtl, telemetry),
          server(telemetry),
          routes(transcoder, guard, limiter, signer, root, telemetry) {
        routes.install(server);
        running = std::make_unique<common::RunningServer>(server);
        client = std::make_unique<httplib::Client>("127.0.0.1", running->port());
        client->set_read_timeout(120);
    }
    httplib::Headers as(std::uint64_t user) const { return {{"Authorization", "Bearer " + signer.issue(user)}}; }

    std::string sampleVideo() const {
        const auto path = (root / "muestra.mp4").string();
        runProcess({"ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "testsrc=duration=4:size=320x240:rate=12",
                    "-f", "lavfi", "-i", "sine=duration=4", "-c:v", "libx264", "-c:a", "aac", "-shortest", path});
        std::ifstream in(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }

    FakeMetadata metadata;
    common::Telemetry telemetry{"test", ""};
    std::filesystem::path root;
    Transcoder transcoder;
    AccessGuard guard;
    TranscodeLimiter limiter{1, 0};
    common::TokenSigner signer{"secreto", std::chrono::seconds(60)};
    common::InstrumentedServer server;
    StreamingRoutes routes;
    std::unique_ptr<common::RunningServer> running;
    std::unique_ptr<httplib::Client> client;
};

}  // namespace

TEST_CASE("subida, transcodificación y reproducción de extremo a extremo") {
    Fixture f("e2e");
    const std::string base = std::string("/videos/") + kVideoId;
    const std::string video = f.sampleVideo();
    REQUIRE_FALSE(video.empty());

    CHECK(f.client->Post(base + "/upload", video, "application/octet-stream")->status == 401);
    CHECK(f.client->Post(base + "/upload", f.as(2), video, "application/octet-stream")->status == 404);  // no es el dueño

    const auto upload = f.client->Post(base + "/upload", f.as(1), video, "application/octet-stream");
    REQUIRE(upload->status == 200);
    const auto result = json::parse(upload->body);
    CHECK(result.at("durationSeconds").get<double>() > 3.0);
    CHECK(result.at("renditions")[0] == "240p");
    CHECK_FALSE(std::filesystem::exists(f.root / (std::string(kVideoId) + ".upload")));

    const std::string stream = std::string("/stream/") + kVideoId + "/";
    const auto manifest = f.client->Get(stream + "manifest.mpd", f.as(1));
    CHECK(manifest->status == 200);
    CHECK(manifest->get_header_value("Content-Type") == "application/dash+xml");
    CHECK(manifest->body.find("<MPD") != std::string::npos);
    CHECK(manifest->get_header_value("Cache-Control").find("must-revalidate") != std::string::npos);

    // Validación condicional: el mismo ETag devuelve 304 sin cuerpo.
    const auto etag = manifest->get_header_value("ETag");
    REQUIRE_FALSE(etag.empty());
    auto conditional = f.as(1);
    conditional.emplace("If-None-Match", etag);
    const auto notModified = f.client->Get(stream + "manifest.mpd", conditional);
    CHECK(notModified->status == 304);
    CHECK(notModified->body.empty());

    const auto segment = f.client->Get(stream + "init-stream0.m4s", f.as(1));
    CHECK(segment->status == 200);
    CHECK(segment->get_header_value("Cache-Control").find("immutable") != std::string::npos);
    CHECK(segment->body.size() > 100);
    CHECK(segment->get_header_value("Content-Type") == "video/iso.segment");
    CHECK(f.client->Get(stream + "no-existe.m4s", f.as(1))->status == 404);
    CHECK(f.client->Get(stream + "manifest.mpd")->status == 401);
    CHECK(f.client->Get(stream + "manifest.mpd", f.as(2))->status == 404);  // video privado ajeno
    CHECK(f.client->Get(stream + "..%2Fsecreto", f.as(1))->status != 200);

    CHECK(f.client->Delete(base + "/files", f.as(2))->status == 404);
    CHECK(f.client->Delete(base + "/files", f.as(1))->status == 204);
    CHECK(f.client->Get(stream + "manifest.mpd", f.as(1))->status == 404);
}

TEST_CASE("un archivo que no es video se rechaza con 422 y no deja residuos") {
    Fixture f("invalid");
    const std::string base = std::string("/videos/") + kVideoId;
    const auto res = f.client->Post(base + "/upload", f.as(1), "esto no es un video", "application/octet-stream");
    CHECK(res->status == 422);
    CHECK_FALSE(std::filesystem::exists(f.root / (std::string(kVideoId) + ".upload")));
}

TEST_CASE("el control de acceso se guarda en caché y expira") {
    Fixture f("cache", std::chrono::seconds(1));
    const std::string stream = std::string("/stream/") + kVideoId + "/manifest.mpd";
    f.client->Get(stream, f.as(1));
    f.client->Get(stream, f.as(1));
    f.client->Get(stream, f.as(1));
    CHECK(f.metadata.calls == 1);
    CHECK(f.guard.cacheHits() == 2);

    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    f.client->Get(stream, f.as(1));
    CHECK(f.metadata.calls == 2);
}

TEST_CASE("si metadata no responde, no se concede acceso ni se memoriza el fallo") {
    common::Telemetry telemetry("test", "");
    AccessGuard guard("http://127.0.0.1:1", std::chrono::seconds(30), telemetry);
    CHECK_FALSE(guard.check(kVideoId, 1, "token").has_value());
    CHECK_FALSE(guard.check(kVideoId, 1, "token").has_value());
    CHECK(guard.cacheHits() == 0);
}

TEST_CASE("las consultas a metadata reutilizan la conexión persistente") {
    FakeMetadata metadata;
    common::Telemetry telemetry("test", "");
    AccessGuard guard(metadata.running->url(), std::chrono::seconds(0), telemetry);  // sin caché: cada llamada consulta
    const std::string token = metadata.signer.issue(1);
    for (int i = 0; i < 4; ++i) REQUIRE(guard.check(kVideoId, 1, token).has_value());
    CHECK(metadata.calls == 4);
    CHECK(telemetry.renderPrometheus().find("tecflix_access_connection_reused_total{service=\"test\"} 3") != std::string::npos);
}

TEST_CASE("con la cola de transcodificación llena, la subida se rechaza con 503 sin consumir recursos") {
    Fixture f("busy");  // límite: 1 transcodificación y ninguna en espera
    const auto occupied = f.limiter.acquire();
    REQUIRE(occupied.has_value());

    const std::string base = std::string("/videos/") + kVideoId;
    const auto res = f.client->Post(base + "/upload", f.as(1), "datos", "application/octet-stream");
    CHECK(res->status == 503);
    CHECK(res->get_header_value("Retry-After") == "10");
    CHECK_FALSE(std::filesystem::exists(f.root / (std::string(kVideoId) + ".upload")));
    CHECK(f.telemetry.renderPrometheus().find("tecflix_transcode_rejected_total") != std::string::npos);
}
