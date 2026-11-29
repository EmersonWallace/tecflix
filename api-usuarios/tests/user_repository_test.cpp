#include <catch2/catch_test_macros.hpp>
#include <filesystem>

#include "tecflix/common/token_signer.hpp"
#include "user_repository.hpp"

using tecflix::users::UserRepository;

namespace {
std::string freshDir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("tecflix_repo_" + name);
    std::filesystem::remove_all(dir);
    return dir.string();
}
}  // namespace

TEST_CASE("registrar, consultar y autenticar un usuario") {
    UserRepository repo(freshDir("basic"), 1000);
    const auto created = repo.create("Ana@Tec.cr", "Ana", "clave-segura");
    REQUIRE(created.has_value());
    REQUIRE(created->quotaBytes == 1000);

    REQUIRE(repo.findById(created->id)->nameText() == "Ana");
    REQUIRE(repo.findByEmail("ana@tec.cr").has_value());
    REQUIRE(repo.authenticate("ana@tec.cr", "clave-segura").has_value());
    REQUIRE_FALSE(repo.authenticate("ana@tec.cr", "otra-clave").has_value());
}

TEST_CASE("no permite correos duplicados") {
    UserRepository repo(freshDir("dup"), 1000);
    REQUIRE(repo.create("a@b.c", "A", "12345678").has_value());
    REQUIRE_FALSE(repo.create("A@B.C", "Otro", "12345678").has_value());
}

TEST_CASE("actualizar perfil cambia nombre y contraseña pero no la cuota") {
    UserRepository repo(freshDir("update"), 1000);
    const auto user = repo.create("u@tec.cr", "U", "12345678");
    const auto updated = repo.updateProfile(user->id, "Nuevo", "87654321");
    REQUIRE(updated->nameText() == "Nuevo");
    REQUIRE(updated->quotaBytes == 1000);
    REQUIRE(repo.authenticate("u@tec.cr", "87654321").has_value());
}

TEST_CASE("eliminar libera el correo para un nuevo registro") {
    UserRepository repo(freshDir("delete"), 1000);
    const auto first = repo.create("x@tec.cr", "X", "12345678");
    REQUIRE(repo.remove(first->id));
    REQUIRE_FALSE(repo.findById(first->id).has_value());
    REQUIRE_FALSE(repo.remove(first->id));

    const auto second = repo.create("x@tec.cr", "X2", "12345678");
    REQUIRE(second.has_value());
    REQUIRE(second->id != first->id);
    REQUIRE(repo.findByEmail("x@tec.cr")->id == second->id);
}

TEST_CASE("la cuota de almacenamiento se respeta") {
    UserRepository repo(freshDir("quota"), 1000);
    const auto user = repo.create("q@tec.cr", "Q", "12345678");
    REQUIRE(*repo.reserveStorage(user->id, 600));
    REQUIRE_FALSE(*repo.reserveStorage(user->id, 600));
    REQUIRE(repo.releaseStorage(user->id, 600));
    REQUIRE(*repo.reserveStorage(user->id, 1000));
    REQUIRE_FALSE(repo.reserveStorage(9999, 1).has_value());
}

TEST_CASE("los tokens firmados se validan y detectan manipulación") {
    tecflix::common::TokenSigner signer("secreto", std::chrono::seconds(60));
    const auto token = signer.issue(42);
    REQUIRE(*signer.verify(token) == 42);
    REQUIRE_FALSE(signer.verify(token + "0").has_value());
    REQUIRE_FALSE(signer.verify("1" + token).has_value());
    REQUIRE_FALSE(tecflix::common::TokenSigner::bearer("Basic abc").has_value());
    REQUIRE(*tecflix::common::TokenSigner::bearer("Bearer abc") == "abc");

    tecflix::common::TokenSigner expired("secreto", std::chrono::seconds(-5));
    REQUIRE_FALSE(expired.verify(expired.issue(1)).has_value());
}
