#pragma once
#include <optional>

#include "tecflix/common/instrumented_server.hpp"
#include "tecflix/common/token_signer.hpp"
#include "user_repository.hpp"

namespace tecflix::users {

/// Endpoints REST del API de usuarios. Los handlers son delgados: validan, delegan en
/// UserRepository y traducen el resultado a HTTP.
class UsersRoutes {
public:
    UsersRoutes(UserRepository& repository, const common::TokenSigner& signer);
    // Calificador &: los handlers capturan this, así que instalar sobre un temporal no compila.
    void install(common::InstrumentedServer& server) &;

private:
    void registerUser(const httplib::Request& req, httplib::Response& res);
    void login(const httplib::Request& req, httplib::Response& res);
    void getUser(const httplib::Request& req, httplib::Response& res);
    void updateUser(const httplib::Request& req, httplib::Response& res);
    void deleteUser(const httplib::Request& req, httplib::Response& res);
    void reserveStorage(const httplib::Request& req, httplib::Response& res);
    void releaseStorage(const httplib::Request& req, httplib::Response& res);

    std::optional<std::uint64_t> authenticated(const httplib::Request& req, httplib::Response& res) const;
    std::optional<std::uint64_t> authorizedForPath(const httplib::Request& req, httplib::Response& res) const;

    UserRepository& repository_;
    const common::TokenSigner& signer_;
};

}  // namespace tecflix::users
