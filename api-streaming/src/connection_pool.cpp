#include "connection_pool.hpp"

namespace tecflix::streaming {

ConnectionPool::ConnectionPool(std::string baseUrl, common::MetricSink& sink, std::size_t maxIdle)
    : baseUrl_(std::move(baseUrl)), sink_(sink), maxIdle_(maxIdle) {}

std::unique_ptr<httplib::Client> ConnectionPool::makeClient() const {
    auto client = std::make_unique<httplib::Client>(baseUrl_);
    client->set_keep_alive(true);
    client->set_connection_timeout(2);
    client->set_read_timeout(5);
    return client;
}

std::unique_ptr<httplib::Client> ConnectionPool::takeIdle() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (idle_.empty()) return nullptr;
    auto client = std::move(idle_.back());
    idle_.pop_back();
    return client;
}

void ConnectionPool::giveBack(std::unique_ptr<httplib::Client> client) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (idle_.size() < maxIdle_) idle_.push_back(std::move(client));
}

httplib::Result ConnectionPool::get(const std::string& path, const httplib::Headers& headers) {
    auto client = takeIdle();
    const bool reused = client != nullptr;
    if (!reused) client = makeClient();

    auto result = client->Get(path, headers);
    if (!result && reused) {
        // El servidor pudo cerrar la conexión ociosa: se reintenta una vez con una conexión nueva.
        sink_.count("access.connection.stale");
        client = makeClient();
        result = client->Get(path, headers);
    } else if (reused) {
        sink_.count("access.connection.reused");
    }
    if (result) giveBack(std::move(client));  // una conexión fallida no se devuelve
    return result;
}

}  // namespace tecflix::streaming
