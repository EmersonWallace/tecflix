include(FetchContent)

if(NOT TARGET httplib::httplib)
  FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.18.0 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(httplib)
endif()

if(NOT TARGET nlohmann_json::nlohmann_json)
  FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(json)
endif()

if(NOT TARGET Catch2::Catch2WithMain)
  FetchContent_Declare(catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.5.2 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(catch2)
endif()

find_package(OpenSSL REQUIRED)

option(TECFLIX_WITH_OTEL "Usar el SDK de OpenTelemetry C++ (OTLP/HTTP)" ON)

add_library(tecflix_common src/token_signer.cpp src/telemetry.cpp)
target_include_directories(tecflix_common PUBLIC include)
target_link_libraries(tecflix_common PUBLIC httplib::httplib nlohmann_json::nlohmann_json OpenSSL::Crypto)
target_compile_features(tecflix_common PUBLIC cxx_std_20)

if(TECFLIX_WITH_OTEL)
  find_package(CURL REQUIRED)
  find_package(Protobuf REQUIRED)
  find_package(opentelemetry-cpp CONFIG REQUIRED)
  target_include_directories(tecflix_common PUBLIC ${OPENTELEMETRY_CPP_INCLUDE_DIRS})
  target_link_libraries(tecflix_common PUBLIC ${OPENTELEMETRY_CPP_LIBRARIES})
  target_compile_definitions(tecflix_common PUBLIC TECFLIX_WITH_OTEL=1)
endif()
