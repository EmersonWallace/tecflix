#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "ladder_planner.hpp"

namespace tecflix::streaming {

/// Construye la lista de argumentos de FFmpeg para generar MPEG-DASH multi-bitrate.
/// Se devuelve como vector (no como texto de shell): no hay interpolación, no hay inyección de comandos.
std::vector<std::string> buildDashArguments(const std::filesystem::path& input,
                                            const std::filesystem::path& outputDirectory,
                                            const std::vector<Rendition>& renditions, bool hasAudio);

}  // namespace tecflix::streaming
