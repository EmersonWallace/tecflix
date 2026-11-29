#pragma once
#include <httplib.h>

#include <chrono>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>

#include "tecflix/common/telemetry.hpp"

namespace tecflix::common {

/// Envoltorio de httplib::Server que añade a todas las rutas: traza y métricas OpenTelemetry,
/// CORS, manejo uniforme de excepciones y los endpoints /health y /metrics.
class InstrumentedServer {
public:
    using Handler = std::function<void(const httplib::Request&, httplib::Response&)>;
    using StreamHandler =
        std::function<void(const httplib::Request&, httplib::Response&, const httplib::ContentReader&)>;

    /// workerThreads: tamaño del pool de hilos. httplib usa por defecto max(8, núcleos-1) y cada conexión
    /// keep-alive ocupa un hilo mientras dura, así que con pocos hilos las conexiones nuevas esperan en cola.
    explicit InstrumentedServer(Telemetry& telemetry, std::size_t workerThreads = 64) : telemetry_(telemetry) {
        server_.new_task_queue = [workerThreads] { return new httplib::ThreadPool(workerThreads); };
        server_.set_default_headers({
            {"Access-Control-Allow-Origin", "*"},
            {"Access-Control-Allow-Headers", "Authorization, Content-Type, Range, traceparent"},
            {"Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS"},
        });
        server_.Options(R"(.*)", [](const httplib::Request&, httplib::Response& res) { res.status = 204; });
        server_.Get("/metrics", [this](const httplib::Request&, httplib::Response& res) {
            res.set_content(telemetry_.renderPrometheus(), "text/plain; version=0.0.4");
        });
        server_.Get("/health", [](const httplib::Request&, httplib::Response& res) {
            res.set_content(R"({"status":"ok"})", "application/json");
        });
    }

    void get(const std::string& pattern, Handler handler) { server_.Get(pattern, wrap("GET", pattern, std::move(handler))); }
    void post(const std::string& pattern, Handler handler) { server_.Post(pattern, wrap("POST", pattern, std::move(handler))); }
    void put(const std::string& pattern, Handler handler) { server_.Put(pattern, wrap("PUT", pattern, std::move(handler))); }
    void del(const std::string& pattern, Handler handler) { server_.Delete(pattern, wrap("DELETE", pattern, std::move(handler))); }

    /// POST cuyo cuerpo se lee por bloques (subida de videos grandes sin cargarlos en memoria).
    void postStream(const std::string& pattern, StreamHandler handler) {
        server_.Post(pattern, [this, pattern, handler = std::move(handler)](
                                  const httplib::Request& req, httplib::Response& res,
                                  const httplib::ContentReader& reader) {
            guarded("POST", pattern, req, res, [&] { handler(req, res, reader); });
        });
    }

    bool listen(const std::string& host, int port) { return server_.listen(host, port); }

    // Variante para pruebas: reservar un puerto libre, atender en otro hilo y detener limpiamente.
    int bindToAnyPort(const std::string& host) { return server_.bind_to_any_port(host); }
    bool listenAfterBind() { return server_.listen_after_bind(); }
    void stop() { server_.stop(); }

    static void json(httplib::Response& res, int status, const nlohmann::json& body) {
        res.status = status;
        res.set_content(body.dump(), "application/json");
    }
    static void error(httplib::Response& res, int status, const std::string& message) {
        json(res, status, {{"error", message}});
    }

private:
    Handler wrap(const std::string& method, const std::string& pattern, Handler handler) {
        return [this, method, pattern, handler = std::move(handler)](const httplib::Request& req,
                                                                    httplib::Response& res) {
            guarded(method, pattern, req, res, [&] { handler(req, res); });
        };
    }

    void guarded(const std::string& method, const std::string& pattern, const httplib::Request& req,
                 httplib::Response& res, const std::function<void()>& action) {
        const auto start = std::chrono::steady_clock::now();
        auto trace = telemetry_.beginRequest(method, pattern, req);
        try {
            action();
        } catch (const nlohmann::json::exception&) {
            error(res, 400, "invalid JSON body");
        } catch (const std::exception&) {
            error(res, 500, "internal error");
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        telemetry_.recordRequest(method, pattern, res.status, elapsed.count());
        trace.finish(res.status);
    }

    httplib::Server server_;
    Telemetry& telemetry_;
};

}  // namespace tecflix::common
