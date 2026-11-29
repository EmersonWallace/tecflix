#pragma once
#include <cstdlib>
#include <string>

namespace tecflix::common {

/// Lee una variable de entorno; si no existe o está vacía devuelve el valor por defecto.
inline std::string envOr(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return (value != nullptr && *value != '\0') ? std::string(value) : fallback;
}

}  // namespace tecflix::common
