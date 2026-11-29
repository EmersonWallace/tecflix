#pragma once
#include <string>

namespace tecflix::common {

/// Destino de métricas propias del dominio (aciertos de caché, duración de FFmpeg, etc.).
/// Las clases de negocio dependen de esta interfaz mínima y no del SDK de telemetría.
class MetricSink {
public:
    virtual ~MetricSink() = default;
    virtual void count(const std::string& name, double delta = 1.0) = 0;
    virtual void observe(const std::string& name, double value) = 0;
};

/// Implementación vacía para pruebas o componentes sin telemetría.
class NullMetricSink final : public MetricSink {
public:
    void count(const std::string&, double) override {}
    void observe(const std::string&, double) override {}
};

}  // namespace tecflix::common
