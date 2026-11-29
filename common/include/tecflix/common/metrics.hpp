#pragma once
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <tuple>

namespace tecflix::common {

/// Registro local con salida en formato de exposición Prometheus (endpoint /metrics).
/// Convive con el exportador OTLP de OpenTelemetry: Prometheus puede scrapear sin necesitar un collector.
class Metrics {
public:
    explicit Metrics(std::string service) : service_(std::move(service)) {}

    void observeRequest(const std::string& method, const std::string& route, int status, double seconds) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& series = series_[std::make_tuple(method, route, status)];
        series.count += 1;
        series.seconds += seconds;
        if (seconds > series.maxSeconds) series.maxSeconds = seconds;
    }

    void increment(const std::string& name, double amount = 1.0) {
        std::lock_guard<std::mutex> lock(mutex_);
        counters_[name] += amount;
    }

    void observeValue(const std::string& name, double value) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& summary = summaries_[name];
        summary.count += 1;
        summary.sum += value;
    }

    std::string render() const {
        std::lock_guard<std::mutex> lock(mutex_);
        std::ostringstream out;
        for (const auto& [key, s] : series_) {
            const auto& [method, route, status] = key;
            const std::string labels = "{service=\"" + service_ + "\",method=\"" + method +
                                       "\",route=\"" + route + "\",status=\"" + std::to_string(status) + "\"}";
            out << "tecflix_http_requests_total" << labels << ' ' << s.count << '\n';
            out << "tecflix_http_request_duration_seconds_sum" << labels << ' ' << s.seconds << '\n';
            out << "tecflix_http_request_duration_seconds_max" << labels << ' ' << s.maxSeconds << '\n';
        }
        for (const auto& [name, value] : counters_) {
            out << "tecflix_" << sanitize(name) << "_total{service=\"" << service_ << "\"} " << value << '\n';
        }
        for (const auto& [name, s] : summaries_) {
            out << "tecflix_" << sanitize(name) << "_sum{service=\"" << service_ << "\"} " << s.sum << '\n';
            out << "tecflix_" << sanitize(name) << "_count{service=\"" << service_ << "\"} " << s.count << '\n';
        }
        return out.str();
    }

private:
    struct Series {
        std::uint64_t count = 0;
        double seconds = 0.0;
        double maxSeconds = 0.0;
    };
    struct Summary {
        std::uint64_t count = 0;
        double sum = 0.0;
    };

    static std::string sanitize(std::string name) {
        for (auto& c : name) {
            if (c == '.' || c == '-') c = '_';
        }
        return name;
    }

    std::string service_;
    mutable std::mutex mutex_;
    std::map<std::tuple<std::string, std::string, int>, Series> series_;
    std::map<std::string, double> counters_;
    std::map<std::string, Summary> summaries_;
};

}  // namespace tecflix::common
