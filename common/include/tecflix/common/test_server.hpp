#pragma once
#include <chrono>
#include <thread>

#include "tecflix/common/instrumented_server.hpp"

namespace tecflix::common {

/// Levanta un InstrumentedServer en un puerto libre durante una prueba (RAII).
class RunningServer {
public:
    explicit RunningServer(InstrumentedServer& server) : server_(server), port_(server.bindToAnyPort("127.0.0.1")) {
        thread_ = std::thread([this] { server_.listenAfterBind(); });
        httplib::Client probe("127.0.0.1", port_);
        for (int attempt = 0; attempt < 200 && !probe.Get("/health"); ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    ~RunningServer() {
        server_.stop();
        if (thread_.joinable()) thread_.join();
    }
    RunningServer(const RunningServer&) = delete;
    RunningServer& operator=(const RunningServer&) = delete;

    int port() const { return port_; }
    std::string url() const { return "http://127.0.0.1:" + std::to_string(port_); }

private:
    InstrumentedServer& server_;
    int port_;
    std::thread thread_;
};

}  // namespace tecflix::common
