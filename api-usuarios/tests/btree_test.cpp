#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <numeric>
#include <random>
#include <vector>

#include "btree.hpp"

using tecflix::users::BTree;

namespace {
std::string tempIndex(const std::string& name) {
    const auto path = std::filesystem::temp_directory_path() / ("tecflix_" + name);
    std::filesystem::remove(path);
    return path.string();
}
}  // namespace

TEST_CASE("el árbol B encuentra todas las claves insertadas en orden aleatorio") {
    BTree tree(tempIndex("random.idx"), 16);
    std::vector<std::uint64_t> keys(5000);
    std::iota(keys.begin(), keys.end(), 1);
    std::shuffle(keys.begin(), keys.end(), std::mt19937_64(42));

    for (auto key : keys) tree.upsert(key, key * 10);

    REQUIRE(tree.size() == keys.size());
    for (auto key : keys) {
        const auto value = tree.find(key);
        REQUIRE(value.has_value());
        REQUIRE(*value == key * 10);
    }
    REQUIRE_FALSE(tree.find(9999999).has_value());
}

TEST_CASE("upsert reemplaza el valor sin duplicar la clave") {
    BTree tree(tempIndex("upsert.idx"));
    tree.upsert(7, 1);
    tree.upsert(7, 2);
    REQUIRE(tree.size() == 1);
    REQUIRE(*tree.find(7) == 2);
}

TEST_CASE("el árbol persiste entre reaperturas del archivo") {
    const auto path = tempIndex("persist.idx");
    {
        BTree tree(path);
        for (std::uint64_t k = 1; k <= 300; ++k) tree.upsert(k, k + 1000);
    }
    BTree reopened(path);
    REQUIRE(reopened.size() == 300);
    REQUIRE(*reopened.find(150) == 1150);
}

TEST_CASE("un árbol vacío no encuentra nada") {
    BTree tree(tempIndex("empty.idx"));
    REQUIRE_FALSE(tree.find(1).has_value());
    REQUIRE(tree.size() == 0);
}

TEST_CASE("la caché LRU registra aciertos en lecturas repetidas") {
    BTree tree(tempIndex("cache.idx"), 64);
    for (std::uint64_t k = 1; k <= 100; ++k) tree.upsert(k, k);
    for (int i = 0; i < 10; ++i) tree.find(50);
    REQUIRE(tree.pages().cacheHits() > 0);
}
