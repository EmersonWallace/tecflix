#ifdef TECFLIX_WITH_MONGO
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>

#include "mongo_video_repository.hpp"
#include "tecflix/common/ids.hpp"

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
    video.tags = {"x", "y"};
    return video;
}
}  // namespace

// Se ejecuta solo si MONGO_URI está definido (en CI lo provee un contenedor mongo:7).
TEST_CASE("MongoVideoRepository cumple el mismo contrato que el repositorio en memoria") {
    const char* uri = std::getenv("MONGO_URI");
    if (uri == nullptr) SKIP("MONGO_URI no configurado");
    MongoVideoRepository repo(uri, "tecflix_test_" + tecflix::common::randomId().substr(0, 8));

    repo.insert(make("a", 1, "b-mio-privado", Visibility::Private, 1));
    repo.insert(make("b", 2, "a-ajeno-publico", Visibility::Public, 2));
    repo.insert(make("c", 2, "c-ajeno-privado", Visibility::Private, 3));

    REQUIRE(repo.findById("a")->tags.size() == 2);
    REQUIRE_FALSE(repo.findById("zzz").has_value());

    ListQuery query;
    query.viewerId = 1;
    query.sortBy = SortField::Title;
    query.ascending = true;
    query.pageSize = 1;
    auto page = repo.list(query);
    REQUIRE(page.total == 2);
    REQUIRE(page.items.size() == 1);
    REQUIRE(page.items[0].id == "b");
    query.page = 2;
    REQUIRE(repo.list(query).items[0].id == "a");

    auto changed = *repo.findById("a");
    changed.title = "cambiado";
    REQUIRE(repo.replace(changed));
    REQUIRE(repo.findById("a")->title == "cambiado");
    REQUIRE(repo.remove("a"));
    REQUIRE_FALSE(repo.remove("a"));
}
#endif
