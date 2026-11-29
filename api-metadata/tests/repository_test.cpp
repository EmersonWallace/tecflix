#include <catch2/catch_test_macros.hpp>

#include "in_memory_video_repository.hpp"

using namespace tecflix::metadata;

namespace {
Video make(const std::string& id, std::uint64_t owner, const std::string& title, Visibility v, std::int64_t at) {
    Video video;
    video.id = id;
    video.ownerId = owner;
    video.author = "autor" + std::to_string(owner);
    video.title = title;
    video.visibility = v;
    video.uploadedAt = at;
    return video;
}
}  // namespace

TEST_CASE("la lista incluye videos propios y públicos, pero no privados ajenos") {
    InMemoryVideoRepository repo;
    repo.insert(make("a", 1, "Mío privado", Visibility::Private, 1));
    repo.insert(make("b", 2, "Ajeno público", Visibility::Public, 2));
    repo.insert(make("c", 2, "Ajeno privado", Visibility::Private, 3));

    ListQuery query;
    query.viewerId = 1;
    const auto page = repo.list(query);
    REQUIRE(page.total == 2);
    REQUIRE(page.items.front().id == "b");  // más reciente primero por defecto
}

TEST_CASE("ordena por título y pagina sin traer toda la lista") {
    InMemoryVideoRepository repo;
    for (int i = 0; i < 5; ++i) {
        repo.insert(make("v" + std::to_string(i), 1, std::string(1, char('e' - i)) + "-titulo", Visibility::Public, i));
    }
    ListQuery query;
    query.viewerId = 1;
    query.sortBy = SortField::Title;
    query.ascending = true;
    query.pageSize = 2;
    query.page = 2;
    const auto page = repo.list(query);
    REQUIRE(page.total == 5);
    REQUIRE(page.items.size() == 2);
    REQUIRE(page.items[0].title == "c-titulo");

    query.page = 9;
    REQUIRE(repo.list(query).items.empty());
}

TEST_CASE("reemplazar y eliminar") {
    InMemoryVideoRepository repo;
    auto video = make("x", 1, "Antes", Visibility::Public, 1);
    repo.insert(video);
    video.title = "Después";
    REQUIRE(repo.replace(video));
    REQUIRE(repo.findById("x")->title == "Después");
    REQUIRE(repo.remove("x"));
    REQUIRE_FALSE(repo.remove("x"));
    REQUIRE_FALSE(repo.replace(video));
}

TEST_CASE("serialización JSON conserva los campos") {
    auto video = make("j", 3, "Json", Visibility::Public, 10);
    video.tags = {"a", "b"};
    const auto back = videoFromJson(toJson(video));
    REQUIRE(back.tags.size() == 2);
    REQUIRE(back.visibility == Visibility::Public);
    REQUIRE(back.visibleTo(99));
}
