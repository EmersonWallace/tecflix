#include "tecflix/common/telemetry.hpp"

#include <map>
#include <mutex>

#ifdef TECFLIX_WITH_OTEL
#include <opentelemetry/context/propagation/global_propagator.h>
#include <opentelemetry/context/propagation/text_map_propagator.h>
#include <opentelemetry/exporters/otlp/otlp_http_exporter_factory.h>
#include <opentelemetry/exporters/otlp/otlp_http_exporter_options.h>
#include <opentelemetry/exporters/otlp/otlp_http_metric_exporter_factory.h>
#include <opentelemetry/exporters/otlp/otlp_http_metric_exporter_options.h>
#include <opentelemetry/metrics/provider.h>
#include <opentelemetry/sdk/metrics/export/periodic_exporting_metric_reader_factory.h>
#include <opentelemetry/sdk/metrics/export/periodic_exporting_metric_reader_options.h>
#include <opentelemetry/sdk/metrics/meter_provider.h>
#include <opentelemetry/sdk/metrics/meter_provider_factory.h>
#include <opentelemetry/sdk/resource/resource.h>
#include <opentelemetry/sdk/trace/batch_span_processor_factory.h>
#include <opentelemetry/sdk/trace/batch_span_processor_options.h>
#include <opentelemetry/sdk/trace/tracer_provider.h>
#include <opentelemetry/sdk/trace/tracer_provider_factory.h>
#include <opentelemetry/trace/propagation/http_trace_context.h>
#include <opentelemetry/trace/provider.h>
#include <opentelemetry/trace/scope.h>

namespace otel_context = opentelemetry::context;
namespace otel_prop = opentelemetry::context::propagation;
namespace otel_trace = opentelemetry::trace;
namespace otel_metrics = opentelemetry::metrics;
namespace otel_sdk_trace = opentelemetry::sdk::trace;
namespace otel_sdk_metrics = opentelemetry::sdk::metrics;
namespace otlp = opentelemetry::exporter::otlp;
namespace nostd = opentelemetry::nostd;
#endif

namespace tecflix::common {

#ifdef TECFLIX_WITH_OTEL
namespace {

class RequestHeaderReader final : public otel_prop::TextMapCarrier {
public:
    explicit RequestHeaderReader(const httplib::Request& request) : request_(request) {}
    nostd::string_view Get(nostd::string_view key) const noexcept override {
        const auto it = request_.headers.find(std::string(key));
        return it == request_.headers.end() ? nostd::string_view{} : nostd::string_view(it->second);
    }
    void Set(nostd::string_view, nostd::string_view) noexcept override {}

private:
    const httplib::Request& request_;
};

class HeaderWriter final : public otel_prop::TextMapCarrier {
public:
    explicit HeaderWriter(httplib::Headers& headers) : headers_(headers) {}
    nostd::string_view Get(nostd::string_view) const noexcept override { return {}; }
    void Set(nostd::string_view key, nostd::string_view value) noexcept override {
        headers_.emplace(std::string(key), std::string(value));
    }

private:
    httplib::Headers& headers_;
};

}  // namespace
#endif

struct RequestTrace::Impl {
#ifdef TECFLIX_WITH_OTEL
    nostd::shared_ptr<otel_trace::Span> span;
    std::unique_ptr<otel_trace::Scope> scope;
#endif
};

RequestTrace::RequestTrace() = default;
RequestTrace::~RequestTrace() = default;
RequestTrace::RequestTrace(RequestTrace&&) noexcept = default;
RequestTrace& RequestTrace::operator=(RequestTrace&&) noexcept = default;

void RequestTrace::finish([[maybe_unused]] int httpStatus) {
#ifdef TECFLIX_WITH_OTEL
    if (!impl_) return;
    const int status = httpStatus == -1 ? 200 : httpStatus;
    impl_->span->SetAttribute("http.response.status_code", status);
    if (status >= 500) impl_->span->SetStatus(otel_trace::StatusCode::kError);
    impl_->scope.reset();  // deja de ser el span activo antes de cerrarlo
    impl_->span->End();
    impl_.reset();
#endif
}

struct Telemetry::Impl {
#ifdef TECFLIX_WITH_OTEL
    std::shared_ptr<otel_sdk_trace::TracerProvider> tracerProvider;
    std::shared_ptr<otel_sdk_metrics::MeterProvider> meterProvider;
    nostd::shared_ptr<otel_trace::Tracer> tracer;
    nostd::unique_ptr<otel_metrics::Histogram<double>> requestDuration;
    nostd::unique_ptr<otel_metrics::Counter<std::uint64_t>> requestCount;
    nostd::shared_ptr<otel_metrics::Meter> meter;
    std::mutex mutex;
    std::map<std::string, nostd::unique_ptr<otel_metrics::Counter<double>>> counters;
    std::map<std::string, nostd::unique_ptr<otel_metrics::Histogram<double>>> histograms;
#endif
    bool exporting = false;
};

Telemetry::Telemetry(std::string serviceName, [[maybe_unused]] const std::string& otlpEndpoint)
    : service_(std::move(serviceName)), metrics_(service_), impl_(std::make_unique<Impl>()) {
#ifdef TECFLIX_WITH_OTEL
    if (otlpEndpoint.empty()) return;
    const auto resource = opentelemetry::sdk::resource::Resource::Create({{"service.name", service_}});

    otlp::OtlpHttpExporterOptions traceOptions;
    traceOptions.url = otlpEndpoint + "/v1/traces";
    auto spanExporter = otlp::OtlpHttpExporterFactory::Create(traceOptions);
    otel_sdk_trace::BatchSpanProcessorOptions batchOptions;
    auto processor = otel_sdk_trace::BatchSpanProcessorFactory::Create(std::move(spanExporter), batchOptions);
    std::unique_ptr<otel_trace::TracerProvider> apiTracerProvider =
        otel_sdk_trace::TracerProviderFactory::Create(std::move(processor), resource);
    impl_->tracerProvider = std::shared_ptr<otel_sdk_trace::TracerProvider>(
        static_cast<otel_sdk_trace::TracerProvider*>(apiTracerProvider.release()));
    otel_trace::Provider::SetTracerProvider(nostd::shared_ptr<otel_trace::TracerProvider>(impl_->tracerProvider));
    impl_->tracer = otel_trace::Provider::GetTracerProvider()->GetTracer(service_);

    otlp::OtlpHttpMetricExporterOptions metricOptions;
    metricOptions.url = otlpEndpoint + "/v1/metrics";
    auto metricExporter = otlp::OtlpHttpMetricExporterFactory::Create(metricOptions);
    otel_sdk_metrics::PeriodicExportingMetricReaderOptions readerOptions;
    readerOptions.export_interval_millis = std::chrono::milliseconds(5000);
    readerOptions.export_timeout_millis = std::chrono::milliseconds(3000);
    auto reader = otel_sdk_metrics::PeriodicExportingMetricReaderFactory::Create(std::move(metricExporter), readerOptions);
    std::unique_ptr<otel_metrics::MeterProvider> apiMeterProvider =
        otel_sdk_metrics::MeterProviderFactory::Create(std::make_unique<otel_sdk_metrics::ViewRegistry>(), resource);
    impl_->meterProvider = std::shared_ptr<otel_sdk_metrics::MeterProvider>(
        static_cast<otel_sdk_metrics::MeterProvider*>(apiMeterProvider.release()));
    impl_->meterProvider->AddMetricReader(std::move(reader));
    otel_metrics::Provider::SetMeterProvider(nostd::shared_ptr<otel_metrics::MeterProvider>(impl_->meterProvider));
    impl_->meter = otel_metrics::Provider::GetMeterProvider()->GetMeter(service_);
    impl_->requestDuration = impl_->meter->CreateDoubleHistogram("http.server.request.duration", "Duración de peticiones HTTP", "s");
    impl_->requestCount = impl_->meter->CreateUInt64Counter("http.server.request.count", "Peticiones HTTP recibidas", "{request}");

    otel_prop::GlobalTextMapPropagator::SetGlobalPropagator(
        nostd::shared_ptr<otel_prop::TextMapPropagator>(new otel_trace::propagation::HttpTraceContext()));
    impl_->exporting = true;
#endif
}

Telemetry::~Telemetry() {
#ifdef TECFLIX_WITH_OTEL
    if (impl_ && impl_->exporting) {
        impl_->tracerProvider->ForceFlush();
        impl_->meterProvider->ForceFlush();
    }
#endif
}

bool Telemetry::exporting() const { return impl_->exporting; }

RequestTrace Telemetry::beginRequest([[maybe_unused]] const std::string& method,
                                     [[maybe_unused]] const std::string& route,
                                     [[maybe_unused]] const httplib::Request& request) {
    RequestTrace trace;
#ifdef TECFLIX_WITH_OTEL
    if (!impl_->exporting) return trace;
    RequestHeaderReader reader(request);
    auto propagator = otel_prop::GlobalTextMapPropagator::GetGlobalPropagator();
    auto current = otel_context::RuntimeContext::GetCurrent();
    const auto extracted = propagator->Extract(reader, current);

    otel_trace::StartSpanOptions options;
    options.kind = otel_trace::SpanKind::kServer;
    options.parent = otel_trace::GetSpan(extracted)->GetContext();

    trace.impl_ = std::make_unique<RequestTrace::Impl>();
    trace.impl_->span = impl_->tracer->StartSpan(
        method + " " + route,
        {{"http.request.method", method}, {"http.route", route}, {"url.path", request.path}}, options);
    trace.impl_->scope = std::make_unique<otel_trace::Scope>(trace.impl_->span);
#endif
    return trace;
}

void Telemetry::recordRequest(const std::string& method, const std::string& route, int status, double seconds) {
    const int effective = status == -1 ? 200 : status;
    metrics_.observeRequest(method, route, effective, seconds);
#ifdef TECFLIX_WITH_OTEL
    if (!impl_->exporting) return;
    const std::map<std::string, std::string> attributes = {
        {"http.request.method", method}, {"http.route", route}, {"http.response.status_code", std::to_string(effective)}};
    impl_->requestDuration->Record(seconds, attributes, otel_context::RuntimeContext::GetCurrent());
    impl_->requestCount->Add(1, attributes);
#endif
}

void Telemetry::injectContext([[maybe_unused]] httplib::Headers& headers) const {
#ifdef TECFLIX_WITH_OTEL
    if (!impl_->exporting) return;
    HeaderWriter writer(headers);
    auto current = otel_context::RuntimeContext::GetCurrent();
    otel_prop::GlobalTextMapPropagator::GetGlobalPropagator()->Inject(writer, current);
#endif
}

void Telemetry::count(const std::string& name, double delta) {
    metrics_.increment(name, delta);
#ifdef TECFLIX_WITH_OTEL
    if (!impl_->exporting) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it = impl_->counters.find(name);
    if (it == impl_->counters.end()) it = impl_->counters.emplace(name, impl_->meter->CreateDoubleCounter("tecflix." + name)).first;
    it->second->Add(delta);
#endif
}

void Telemetry::observe(const std::string& name, double value) {
    metrics_.observeValue(name, value);
#ifdef TECFLIX_WITH_OTEL
    if (!impl_->exporting) return;
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it = impl_->histograms.find(name);
    if (it == impl_->histograms.end()) it = impl_->histograms.emplace(name, impl_->meter->CreateDoubleHistogram("tecflix." + name)).first;
    auto context = otel_context::RuntimeContext::GetCurrent();
    it->second->Record(value, context);
#endif
}

}  // namespace tecflix::common
