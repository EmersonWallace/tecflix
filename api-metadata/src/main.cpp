#include <iostream>
#include <memory>

#include "in_memory_video_repository.hpp"
#include "metadata_routes.hpp"
#include "mongo_video_repository.hpp"
#include "tecflix/common/env.hpp"

using tecflix::common::envOr;
using namespace tecflix::metadata;

namespace {

std::unique_ptr<VideoRepository> makeRepository() {
#ifdef TECFLIX_WITH_MONGO
    const auto uri = envOr("MONGO_URI", "");
    if (!uri.empty()) return std::make_unique<MongoVideoRepository>(uri, envOr("MONGO_DB", "tecflix"));
#endif
    std::cerr << "MONGO_URI no configurado (o sin soporte Mongo): usando repositorio en memoria (solo desarrollo)\n";
    return std::make_unique<InMemoryVideoRepository>();
}

}  // namespace

int main() {
    const auto port = std::stoi(envOr("PORT", "8082"));
    tecflix::common::Telemetry telemetry("api-metadata", envOr("OTEL_EXPORTER_OTLP_ENDPOINT", ""));
    tecflix::common::TokenSigner signer(envOr("TOKEN_SECRET", "dev-secret-change-me"), std::chrono::hours(12));
    auto repository = makeRepository();
    tecflix::common::InstrumentedServer server(telemetry, std::stoul(envOr("HTTP_THREADS", "64")));
    MetadataRoutes routes(*repository, signer);  // debe vivir mientras el servidor atiende
    routes.install(server);

    std::cout << "api-metadata escuchando en :" << port << std::endl;
    return server.listen("0.0.0.0", port) ? 0 : 1;
}
