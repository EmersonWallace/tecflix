#include <iostream>

#include "tecflix/common/env.hpp"
#include "tecflix/common/instrumented_server.hpp"
#include "tecflix/common/token_signer.hpp"
#include "user_repository.hpp"
#include "users_routes.hpp"

using tecflix::common::envOr;

int main() {
    const auto port = std::stoi(envOr("PORT", "8081"));
    const auto quota = std::stoull(envOr("QUOTA_BYTES", "2147483648"));  // 2 GiB
    const auto indexCache = std::stoul(envOr("INDEX_CACHE_PAGES", "4096"));

    tecflix::common::Telemetry telemetry("api-usuarios", envOr("OTEL_EXPORTER_OTLP_ENDPOINT", ""));
    tecflix::users::UserRepository repository(envOr("DATA_DIR", "./data"), quota, &telemetry, indexCache);
    tecflix::common::TokenSigner signer(envOr("TOKEN_SECRET", "dev-secret-change-me"), std::chrono::hours(12));
    tecflix::common::InstrumentedServer server(telemetry, std::stoul(envOr("HTTP_THREADS", "64")));
    tecflix::users::UsersRoutes routes(repository, signer);  // debe vivir mientras el servidor atiende
    routes.install(server);

    std::cout << "api-usuarios escuchando en :" << port << std::endl;
    return server.listen("0.0.0.0", port) ? 0 : 1;
}
