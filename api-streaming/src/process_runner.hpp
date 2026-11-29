#pragma once
#include <string>
#include <vector>

namespace tecflix::streaming {

struct ProcessResult {
    int exitCode = -1;
    std::string output;  // stdout
};

/// Ejecuta un programa sin pasar por el shell (posix_spawnp) y captura su salida estándar.
ProcessResult runProcess(const std::vector<std::string>& arguments);

}  // namespace tecflix::streaming
