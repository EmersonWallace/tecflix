#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>

#include "tecflix/common/test_server.hpp"
#include "user_repository.hpp"
#include "users_routes.hpp"

using nlohmann::json;
using namespace tecflix;

namespace {

struct Fixture {
    explicit Fixture(const std::string& name)
        : dir(std::filesystem::temp_directory_path() / ("tecflix_routes_" + name)),
          repository((std::filesystem::remove_all(dir), dir.string()), 1000, &telemetry),
          signer("secreto", std::chrono::seconds(60)),
          server(telemetry),
          routes(repository, signer) {
        routes.install(server);
        running = std::make_unique<common::RunningServer>(server);
        client = std::make_unique<httplib::Client>("127.0.0.1", running->port());
    }

    json registerUser(const std::string& email = "ana@tec.cr") {
        const auto res = client->Post("/users", json{{"email", email}, {"name", "Ana"}, {"password", "clave-segura"}}.dump(), "application/json");
        return json::parse(res->body);
    }
    std::string login(const std::string& email = "ana@tec.cr") {
        const auto res = client->Post("/auth/login", json{{"email", email}, {"password", "clave-segura"}}.dump(), "application/json");
        return json::parse(res->body).at("token");
    }
    httplib::Headers auth(const std::string& token) const { return {{"Authorization", "Bearer " + token}}; }

    std::filesystem::path dir;
    common::Telemetry telemetry{"test", ""};
    users::UserRepository repository;
    common::TokenSigner signer;
    common::InstrumentedServer server;
    users::UsersRoutes routes;
    std::unique_ptr<common::RunningServer> running;
    std::unique_ptr<httplib::Client> client;
};

}  // namespace

TEST_CASE("registro: validaciones, éxito y correo duplicado") {
    Fixture f("register");
    CHECK(f.client->Post("/users", json{{"email", "malo"}, {"name", "A"}, {"password", "12345678"}}.dump(), "application/json")->status == 400);
    CHECK(f.client->Post("/users", json{{"email", "a@b.c"}, {"name", "A"}, {"password", "corta"}}.dump(), "application/json")->status == 400);
    CHECK(f.client->Post("/users", "no es json", "application/json")->status == 400);

    const auto created = f.registerUser();
    CHECK(created.at("id") == 1);
    CHECK(created.at("quotaBytes") == 1000);
    CHECK(f.client->Post("/users", json{{"email", "ANA@tec.cr"}, {"name", "Otra"}, {"password", "12345678"}}.dump(), "application/json")->status == 409);
}

TEST_CASE("login devuelve token y rechaza credenciales inválidas") {
    Fixture f("login");
    f.registerUser();
    CHECK(f.client->Post("/auth/login", json{{"email", "ana@tec.cr"}, {"password", "incorrecta"}}.dump(), "application/json")->status == 401);
    CHECK_FALSE(f.login().empty());
}

TEST_CASE("consultar usuario exige token propio") {
    Fixture f("get");
    f.registerUser();
    f.registerUser("bob@tec.cr");
    const auto ana = f.login();

    CHECK(f.client->Get("/users/1")->status == 401);
    CHECK(f.client->Get("/users/1", f.auth("token.invalido.x"))->status == 401);
    CHECK(f.client->Get("/users/2", f.auth(ana))->status == 403);
    const auto ok = f.client->Get("/users/1", f.auth(ana));
    CHECK(ok->status == 200);
    CHECK(json::parse(ok->body).at("name") == "Ana");
}

TEST_CASE("actualizar y eliminar usuario") {
    Fixture f("update");
    f.registerUser();
    const auto token = f.login();

    CHECK(f.client->Put("/users/1", f.auth(token), json{{"name", ""}}.dump(), "application/json")->status == 400);
    CHECK(f.client->Put("/users/1", f.auth(token), json{{"password", "x"}}.dump(), "application/json")->status == 400);
    const auto updated = f.client->Put("/users/1", f.auth(token), json{{"name", "Nuevo"}, {"password", "otra-clave-1"}}.dump(), "application/json");
    CHECK(updated->status == 200);
    CHECK(json::parse(updated->body).at("name") == "Nuevo");

    CHECK(f.client->Delete("/users/1", f.auth(token))->status == 204);
    CHECK(f.client->Delete("/users/1", f.auth(token))->status == 404);
    CHECK(f.client->Get("/users/1", f.auth(token))->status == 404);
    CHECK(f.client->Put("/users/1", f.auth(token), json{{"name", "X"}}.dump(), "application/json")->status == 404);
}

TEST_CASE("la reserva de almacenamiento respeta la cuota") {
    Fixture f("quota");
    f.registerUser();
    const auto token = f.login();
    const auto reserve = [&](std::uint64_t bytes) {
        return f.client->Post("/users/1/storage/reserve", f.auth(token), json{{"bytes", bytes}}.dump(), "application/json")->status;
    };
    CHECK(reserve(600) == 204);
    CHECK(reserve(600) == 409);
    CHECK(f.client->Post("/users/1/storage/release", f.auth(token), json{{"bytes", 600}}.dump(), "application/json")->status == 204);
    CHECK(reserve(1000) == 204);

    f.repository.remove(1);
    CHECK(reserve(1) == 404);
    CHECK(f.client->Post("/users/1/storage/release", f.auth(token), json{{"bytes", 1}}.dump(), "application/json")->status == 404);
}

TEST_CASE("health y metrics responden y registran las peticiones") {
    Fixture f("metrics");
    f.registerUser();
    CHECK(f.client->Get("/health")->status == 200);
    const auto metrics = f.client->Get("/metrics");
    CHECK(metrics->status == 200);
    CHECK(metrics->body.find("tecflix_http_requests_total") != std::string::npos);
    CHECK(metrics->body.find("status=\"201\"") != std::string::npos);
    CHECK(f.client->Options("/users")->status == 204);
}
