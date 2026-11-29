#include <catch2/catch_test_macros.hpp>
#include <memory>

#include "in_memory_video_repository.hpp"
#include "metadata_routes.hpp"
#include "tecflix/common/test_server.hpp"

using nlohmann::json;
using namespace tecflix;

namespace {

struct Fixture {
    Fixture()
        : signer("secreto", std::chrono::seconds(60)), server(telemetry), routes(repository, signer) {
        routes.install(server);
        running = std::make_unique<common::RunningServer>(server);
        client = std::make_unique<httplib::Client>("127.0.0.1", running->port());
    }
    httplib::Headers as(std::uint64_t user) const { return {{"Authorization", "Bearer " + signer.issue(user)}}; }

    json create(std::uint64_t owner, const std::string& title, const std::string& visibility = "private") {
        const auto res = client->Post("/videos", as(owner), json{{"title", title}, {"author", "autor"}, {"visibility", visibility}, {"sizeBytes", 500}}.dump(), "application/json");
        return json::parse(res->body);
    }

    common::Telemetry telemetry{"test", ""};
    metadata::InMemoryVideoRepository repository;
    common::TokenSigner signer;
    common::InstrumentedServer server;
    metadata::MetadataRoutes routes;
    std::unique_ptr<common::RunningServer> running;
    std::unique_ptr<httplib::Client> client;
};

}  // namespace

TEST_CASE("crear video exige token y título") {
    Fixture f;
    CHECK(f.client->Post("/videos", json{{"title", "x"}}.dump(), "application/json")->status == 401);
    CHECK(f.client->Post("/videos", f.as(1), json{{"title", ""}}.dump(), "application/json")->status == 400);
    const auto video = f.create(1, "Mi video");
    CHECK(video.at("status") == "processing");
    CHECK(video.at("ownerId") == 1);
    CHECK(video.at("id").get<std::string>().size() == 32);
}

TEST_CASE("la lista respeta visibilidad, orden y paginación") {
    Fixture f;
    f.create(1, "b-privado-mio");
    f.create(2, "a-publico-ajeno", "public");
    f.create(2, "c-privado-ajeno");

    CHECK(f.client->Get("/videos")->status == 401);
    const auto res = f.client->Get("/videos?sort=title&order=asc&pageSize=1&page=2", f.as(1));
    const auto body = json::parse(res->body);
    CHECK(body.at("total") == 2);
    CHECK(body.at("items").size() == 1);
    CHECK(body.at("items")[0].at("title") == "b-privado-mio");

    const auto bad = json::parse(f.client->Get("/videos?page=abc&pageSize=0&sort=author", f.as(1))->body);
    CHECK(bad.at("page") == 1);
    CHECK(bad.at("pageSize") == 12);
    CHECK(json::parse(f.client->Get("/videos?pageSize=999", f.as(1))->body).at("pageSize") == 50);
}

TEST_CASE("un video privado ajeno no revela su existencia") {
    Fixture f;
    const auto id = f.create(1, "secreto").at("id").get<std::string>();
    CHECK(f.client->Get("/videos/" + id, f.as(1))->status == 200);
    CHECK(f.client->Get("/videos/" + id, f.as(2))->status == 404);
    CHECK(f.client->Get("/videos/" + id)->status == 401);
    CHECK(f.client->Get("/videos/00000000000000000000000000000000", f.as(1))->status == 404);
}

TEST_CASE("solo el dueño edita o elimina") {
    Fixture f;
    const auto id = f.create(1, "original").at("id").get<std::string>();
    const std::string path = "/videos/" + id;

    CHECK(f.client->Put(path, f.as(2), json{{"title", "hack"}}.dump(), "application/json")->status == 404);
    const auto edited = f.client->Put(path, f.as(1), json{{"title", "nuevo"}, {"tags", {"a", "b"}}, {"visibility", "public"}, {"status", "ready"}, {"durationSeconds", 12.5}}.dump(), "application/json");
    CHECK(edited->status == 200);
    const auto body = json::parse(edited->body);
    CHECK(body.at("title") == "nuevo");
    CHECK(body.at("visibility") == "public");
    CHECK(body.at("status") == "ready");
    CHECK(body.at("durationSeconds") == 12.5);

    CHECK(f.client->Delete(path, f.as(2))->status == 404);
    const auto removed = f.client->Delete(path, f.as(1));
    CHECK(removed->status == 200);
    CHECK(json::parse(removed->body).at("sizeBytes") == 500);
    CHECK(f.client->Get(path, f.as(1))->status == 404);
}

TEST_CASE("el cuerpo JSON inválido responde 400") {
    Fixture f;
    CHECK(f.client->Post("/videos", f.as(1), "{no-json", "application/json")->status == 400);
}
