#include <iostream>

#include "access_guard.hpp"
#include "streaming_routes.hpp"
#include "tecflix/common/env.hpp"

using tecflix::common::envOr;
using namespace tecflix::streaming;

int main() {
    const auto port = std::stoi(envOr("PORT", "8083"));
    const std::filesystem::path mediaRoot = envOr("MEDIA_DIR", "./media");
    const auto ttl = std::stoi(envOr("ACCESS_CACHE_SECONDS", "30"));

    tecflix::common::Telemetry telemetry("api-streaming", envOr("OTEL_EXPORTER_OTLP_ENDPOINT", ""));
    tecflix::common::TokenSigner signer(envOr("TOKEN_SECRET", "dev-secret-change-me"), std::chrono::hours(12));
    AccessGuard guard(envOr("METADATA_URL", "http://localhost:8082"), std::chrono::seconds(ttl), telemetry);
    Transcoder transcoder(mediaRoot, &telemetry);
    tecflix::common::InstrumentedServer server(telemetry);
    StreamingRoutes routes(transcoder, guard, signer, mediaRoot);  // debe vivir mientras el servidor atiende
    routes.install(server);

    std::cout << "api-streaming escuchando en :" << port << std::endl;
    return server.listen("0.0.0.0", port) ? 0 : 1;
}
