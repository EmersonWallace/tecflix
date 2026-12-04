// Microbenchmark del árbol B en disco: inserciones y búsquedas aleatorias.
// Uso: btree_bench [claves=20000] [páginas_en_caché=128]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <numeric>
#include <random>
#include <vector>

#include "btree.hpp"

int main(int argc, char** argv) {
    const std::size_t count = argc > 1 ? std::stoul(argv[1]) : 20000;
    const std::size_t cache = argc > 2 ? std::stoul(argv[2]) : 128;
    const auto path = (std::filesystem::temp_directory_path() / "tecflix_btree_bench.idx").string();
    std::filesystem::remove(path);

    std::vector<std::uint64_t> keys(count);
    std::iota(keys.begin(), keys.end(), 1);
    std::shuffle(keys.begin(), keys.end(), std::mt19937_64(7));

    using Clock = std::chrono::steady_clock;
    tecflix::users::BTree tree(path, cache);

    const auto insertStart = Clock::now();
    for (auto key : keys) tree.upsert(key, key);
    const std::chrono::duration<double> insertTime = Clock::now() - insertStart;

    std::shuffle(keys.begin(), keys.end(), std::mt19937_64(11));
    const auto findStart = Clock::now();
    std::size_t found = 0;
    for (auto key : keys) found += tree.find(key).has_value();
    const std::chrono::duration<double> findTime = Clock::now() - findStart;

    std::printf("{\"keys\":%zu,\"cache_pages\":%zu,\"insert_per_s\":%.0f,\"find_per_s\":%.0f,\"found\":%zu,\"cache_hits\":%llu,\"cache_misses\":%llu}\n",
                count, cache, count / insertTime.count(), count / findTime.count(), found,
                static_cast<unsigned long long>(tree.pages().cacheHits()),
                static_cast<unsigned long long>(tree.pages().cacheMisses()));
    std::filesystem::remove(path);
    return found == count ? 0 : 1;
}
