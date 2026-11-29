#include "ladder_planner.hpp"

namespace tecflix::streaming {

namespace {
const std::vector<Rendition> kLadder = {
    {"240p", 240, 400}, {"360p", 360, 800}, {"480p", 480, 1400}, {"720p", 720, 2800}, {"1080p", 1080, 5000},
};
}

std::vector<Rendition> LadderPlanner::plan(int sourceHeight) {
    std::vector<Rendition> chosen;
    for (const auto& rendition : kLadder) {
        if (rendition.height <= sourceHeight) chosen.push_back(rendition);
    }
    // Una fuente más pequeña que el peldaño más bajo igual necesita al menos una salida.
    if (chosen.empty()) chosen.push_back(kLadder.front());
    return chosen;
}

}  // namespace tecflix::streaming
