#include "users_routes.hpp"

namespace tecflix::users {

using common::InstrumentedServer;
using nlohmann::json;

namespace {

json toJson(const UserRecord& user) {
    return {{"id", user.id},
            {"email", user.emailText()},
            {"name", user.nameText()},
            {"quotaBytes", user.quotaBytes},
            {"usedBytes", user.usedBytes}};
}

bool validEmail(const std::string& email) {
    return email.size() < kEmailCapacity && email.find('@') != std::string::npos && email.find(' ') == std::string::npos;
}

}  // namespace

UsersRoutes::UsersRoutes(UserRepository& repository, const common::TokenSigner& signer)
    : repository_(repository), signer_(signer) {}

void UsersRoutes::install(InstrumentedServer& server) & {
    server.post("/users", [this](const auto& req, auto& res) { registerUser(req, res); });
    server.post("/auth/login", [this](const auto& req, auto& res) { login(req, res); });
    server.get(R"(/users/(\d+))", [this](const auto& req, auto& res) { getUser(req, res); });
    server.put(R"(/users/(\d+))", [this](const auto& req, auto& res) { updateUser(req, res); });
    server.del(R"(/users/(\d+))", [this](const auto& req, auto& res) { deleteUser(req, res); });
    server.post(R"(/users/(\d+)/storage/reserve)", [this](const auto& req, auto& res) { reserveStorage(req, res); });
    server.post(R"(/users/(\d+)/storage/release)", [this](const auto& req, auto& res) { releaseStorage(req, res); });
}

std::optional<std::uint64_t> UsersRoutes::authenticated(const httplib::Request& req, httplib::Response& res) const {
    const auto token = common::TokenSigner::bearer(req.get_header_value("Authorization"));
    const auto userId = token ? signer_.verify(*token) : std::nullopt;
    if (!userId) InstrumentedServer::error(res, 401, "missing or invalid token");
    return userId;
}

std::optional<std::uint64_t> UsersRoutes::authorizedForPath(const httplib::Request& req, httplib::Response& res) const {
    const auto userId = authenticated(req, res);
    if (!userId) return std::nullopt;
    if (*userId != std::stoull(req.matches[1])) {
        InstrumentedServer::error(res, 403, "forbidden");
        return std::nullopt;
    }
    return userId;
}

void UsersRoutes::registerUser(const httplib::Request& req, httplib::Response& res) {
    const auto body = json::parse(req.body);
    const auto email = body.value("email", "");
    const auto name = body.value("name", "");
    const auto password = body.value("password", "");
    if (!validEmail(email) || name.empty() || name.size() >= kNameCapacity || password.size() < 8) {
        return InstrumentedServer::error(res, 400, "email, name (<64) and password (>=8) are required");
    }
    const auto user = repository_.create(email, name, password);
    if (!user) return InstrumentedServer::error(res, 409, "email already registered");
    InstrumentedServer::json(res, 201, toJson(*user));
}

void UsersRoutes::login(const httplib::Request& req, httplib::Response& res) {
    const auto body = json::parse(req.body);
    const auto user = repository_.authenticate(body.value("email", ""), body.value("password", ""));
    if (!user) return InstrumentedServer::error(res, 401, "invalid credentials");
    InstrumentedServer::json(res, 200, {{"token", signer_.issue(user->id)}, {"user", toJson(*user)}});
}

void UsersRoutes::getUser(const httplib::Request& req, httplib::Response& res) {
    if (!authorizedForPath(req, res)) return;
    const auto user = repository_.findById(std::stoull(req.matches[1]));
    if (!user) return InstrumentedServer::error(res, 404, "user not found");
    InstrumentedServer::json(res, 200, toJson(*user));
}

void UsersRoutes::updateUser(const httplib::Request& req, httplib::Response& res) {
    if (!authorizedForPath(req, res)) return;
    const auto body = json::parse(req.body);
    std::optional<std::string> name, password;
    if (body.contains("name")) name = body.at("name").get<std::string>();
    if (body.contains("password")) password = body.at("password").get<std::string>();
    if ((name && (name->empty() || name->size() >= kNameCapacity)) || (password && password->size() < 8)) {
        return InstrumentedServer::error(res, 400, "invalid name or password");
    }
    const auto user = repository_.updateProfile(std::stoull(req.matches[1]), name, password);
    if (!user) return InstrumentedServer::error(res, 404, "user not found");
    InstrumentedServer::json(res, 200, toJson(*user));
}

void UsersRoutes::deleteUser(const httplib::Request& req, httplib::Response& res) {
    if (!authorizedForPath(req, res)) return;
    if (!repository_.remove(std::stoull(req.matches[1]))) return InstrumentedServer::error(res, 404, "user not found");
    res.status = 204;
}

void UsersRoutes::reserveStorage(const httplib::Request& req, httplib::Response& res) {
    if (!authorizedForPath(req, res)) return;
    const auto bytes = json::parse(req.body).value("bytes", std::uint64_t{0});
    const auto outcome = repository_.reserveStorage(std::stoull(req.matches[1]), bytes);
    if (!outcome) return InstrumentedServer::error(res, 404, "user not found");
    if (!*outcome) return InstrumentedServer::error(res, 409, "storage quota exceeded");
    res.status = 204;
}

void UsersRoutes::releaseStorage(const httplib::Request& req, httplib::Response& res) {
    if (!authorizedForPath(req, res)) return;
    const auto bytes = json::parse(req.body).value("bytes", std::uint64_t{0});
    if (!repository_.releaseStorage(std::stoull(req.matches[1]), bytes)) {
        return InstrumentedServer::error(res, 404, "user not found");
    }
    res.status = 204;
}

}  // namespace tecflix::users
