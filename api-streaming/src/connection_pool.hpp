#pragma once
#include <httplib.h>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "tecflix/common/metric_sink.hpp"

namespace tecflix::streaming {

/// Reserva de clientes HTTP con conexión persistente (keep-alive) hacia un mismo servidor.
/// Evita el apretón de manos TCP en cada consulta: con cientos de reproductores pidiendo segmentos,
/// ese coste se paga en cada fallo del caché de accesos.
class ConnectionPool {
public:
    ConnectionPool(std::string baseUrl, common::MetricSink& sink, std::size_t maxIdle = 32);

    httplib::Result get(const std::string& path, const httplib::Headers& headers);

private:
    std::unique_ptr<httplib::Client> makeClient() const;
    std::unique_ptr<httplib::Client> takeIdle();
    void giveBack(std::unique_ptr<httplib::Client> client);

    std::string baseUrl_;
    common::MetricSink& sink_;
    std::size_t maxIdle_;
    std::mutex mutex_;
    std::vector<std::unique_ptr<httplib::Client>> idle_;
};

}  // namespace tecflix::streaming
