#include <catch2/catch_test_macros.hpp>

#include "password_hasher.hpp"
#include "user_repository.hpp"

using namespace tecflix::users;

TEST_CASE("el hash depende de la sal y verifica la contraseña correcta") {
    const auto saltA = PasswordHasher::randomSalt();
    const auto saltB = PasswordHasher::randomSalt();
    REQUIRE(saltA != saltB);

    const auto hash = PasswordHasher::derive("secreto-1234", saltA);
    REQUIRE(PasswordHasher::verify("secreto-1234", saltA, hash));
    REQUIRE_FALSE(PasswordHasher::verify("secreto-1235", saltA, hash));
    REQUIRE(PasswordHasher::derive("secreto-1234", saltB) != hash);
}

TEST_CASE("la clave del correo es estable y normaliza mayúsculas") {
    REQUIRE(UserRepository::normalizeEmail("Ana@TEC.cr") == "ana@tec.cr");
    REQUIRE(UserRepository::emailKey("a@b.c") == UserRepository::emailKey("a@b.c"));
    REQUIRE(UserRepository::emailKey("a@b.c") != UserRepository::emailKey("a@b.d"));
}
