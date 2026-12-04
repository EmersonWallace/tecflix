#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <thread>
#include <vector>

#include "transcode_limiter.hpp"

using tecflix::streaming::TranscodeLimiter;

TEST_CASE("nunca corren más transcodificaciones que el límite") {
    TranscodeLimiter limiter(2, 10);
    std::atomic<int> active{0}, peak{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < 8; ++i) {
        workers.emplace_back([&] {
            const auto permit = limiter.acquire();
            REQUIRE(permit.has_value());
            const int now = ++active;
            int seen = peak.load();
            while (now > seen && !peak.compare_exchange_weak(seen, now)) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            --active;
        });
    }
    for (auto& w : workers) w.join();
    CHECK(peak.load() <= 2);
    CHECK(limiter.running() == 0);
}

TEST_CASE("con la cola llena se rechaza de inmediato") {
    TranscodeLimiter limiter(1, 0);
    auto first = limiter.acquire();
    REQUIRE(first.has_value());
    CHECK_FALSE(limiter.acquire().has_value());
    first.reset();
    CHECK(limiter.acquire().has_value());
}

TEST_CASE("quien espera recibe el cupo cuando se libera") {
    TranscodeLimiter limiter(1, 1);
    auto first = limiter.acquire();
    std::atomic<bool> got{false};
    std::thread waiter([&] {
        const auto permit = limiter.acquire();
        got = permit.has_value();
    });
    while (limiter.waiting() == 0) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    CHECK_FALSE(got.load());
    first.reset();
    waiter.join();
    CHECK(got.load());
}
