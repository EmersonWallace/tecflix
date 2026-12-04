#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <set>
#include <thread>
#include <vector>

#include "user_repository.hpp"

using tecflix::users::UserRepository;

namespace {
std::string freshDir(const std::string& name) {
    const auto dir = std::filesystem::temp_directory_path() / ("tecflix_multi_" + name);
    std::filesystem::remove_all(dir);
    return dir.string();
}
}  // namespace

// Dos repositorios sobre el mismo directorio simulan dos instancias del API (cada uno tiene su propia
// caché de páginas y su propio descriptor de bloqueo, igual que dos procesos).
TEST_CASE("una instancia ve de inmediato los usuarios creados por la otra") {
    const auto dir = freshDir("visibility");
    UserRepository a(dir, 1000);
    UserRepository b(dir, 1000);

    const auto created = a.create("ana@tec.cr", "Ana", "clave-segura");
    REQUIRE(created.has_value());
    CHECK(b.findById(created->id).has_value());
    CHECK(b.findByEmail("ANA@tec.cr").has_value());
    CHECK(b.authenticate("ana@tec.cr", "clave-segura").has_value());

    // y al revés, incluyendo cambios sobre un registro que b ya tenía en caché
    const auto second = b.create("beto@tec.cr", "Beto", "clave-segura");
    REQUIRE(second.has_value());
    CHECK(second->id != created->id);
    CHECK(a.findById(second->id).has_value());
    REQUIRE(a.reserveStorage(created->id, 400).value());
    CHECK(b.findById(created->id)->usedBytes == 400);
    CHECK_FALSE(b.create("ana@tec.cr", "Duplicada", "clave-segura").has_value());
}

TEST_CASE("la baja hecha en una instancia se refleja en la otra") {
    const auto dir = freshDir("delete");
    UserRepository a(dir, 1000);
    UserRepository b(dir, 1000);
    const auto user = a.create("x@tec.cr", "X", "clave-segura");
    REQUIRE(b.findById(user->id).has_value());
    REQUIRE(a.remove(user->id));
    CHECK_FALSE(b.findById(user->id).has_value());
    CHECK(b.create("x@tec.cr", "X2", "clave-segura").has_value());
}

TEST_CASE("registros concurrentes desde dos instancias no corrompen el índice") {
    const auto dir = freshDir("concurrent");
    UserRepository a(dir, 1000);
    UserRepository b(dir, 1000);
    constexpr int kPerInstance = 150;
    std::set<std::uint64_t> ids[2];

    auto worker = [&](UserRepository& repo, const std::string& prefix, std::set<std::uint64_t>& out) {
        for (int i = 0; i < kPerInstance; ++i) {
            const auto user = repo.create(prefix + std::to_string(i) + "@tec.cr", "N", "clave-segura");
            REQUIRE(user.has_value());
            out.insert(user->id);
        }
    };
    std::thread t1(worker, std::ref(a), "a", std::ref(ids[0]));
    std::thread t2(worker, std::ref(b), "b", std::ref(ids[1]));
    t1.join();
    t2.join();

    // todos los ids son únicos y todos los usuarios se encuentran desde ambas instancias
    std::set<std::uint64_t> all(ids[0]);
    all.insert(ids[1].begin(), ids[1].end());
    CHECK(all.size() == 2 * kPerInstance);
    for (int i = 0; i < kPerInstance; ++i) {
        CHECK(a.findByEmail("b" + std::to_string(i) + "@tec.cr").has_value());
        CHECK(b.findByEmail("a" + std::to_string(i) + "@tec.cr").has_value());
    }
}
