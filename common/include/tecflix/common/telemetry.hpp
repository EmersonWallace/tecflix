#pragma once
#include <httplib.h>

#include <memory>
#include <string>

#include "tecflix/common/metric_sink.hpp"
#include "tecflix/common/metrics.hpp"

namespace tecflix::common {

/// Span de una petición entrante. Mientras vive, es el span activo del hilo,
/// por lo que las llamadas salientes (Telemetry::injectContext) quedan en la misma traza.
class RequestTrace {
public:
    RequestTrace();
    ~RequestTrace();
    RequestTrace(RequestTrace&&) noexcept;
    RequestTrace& operator=(RequestTrace&&) noexcept;

    void finish(int httpStatus);

private:
    friend class Telemetry;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Punto único de OpenTelemetry del servicio: traces y métricas exportados por OTLP/HTTP,
/// propagación W3C traceparent entre APIs y, en paralelo, métricas Prometheus en /metrics.
/// Con endpoint vacío (o compilado sin OpenTelemetry) solo funciona la parte local.
class Telemetry final : public MetricSink {
public:
    Telemetry(std::string serviceName, const std::string& otlpEndpoint);
    ~Telemetry() override;
    Telemetry(const Telemetry&) = delete;
    Telemetry& operator=(const Telemetry&) = delete;

    RequestTrace beginRequest(const std::string& method, const std::string& route, const httplib::Request& request);
    void recordRequest(const std::string& method, const std::string& route, int status, double seconds);

    /// Añade el encabezado traceparent del span activo a una petición saliente.
    void injectContext(httplib::Headers& headers) const;

    void count(const std::string& name, double delta = 1.0) override;
    void observe(const std::string& name, double value) override;

    std::string renderPrometheus() const { return metrics_.render(); }
    bool exporting() const;

private:
    struct Impl;
    std::string service_;
    Metrics metrics_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tecflix::common
