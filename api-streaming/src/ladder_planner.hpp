#pragma once
#include <string>
#include <vector>

namespace tecflix::streaming {

struct Rendition {
    std::string name;  // p. ej. "720p"
    int height;
    int videoKbps;
};

/// Decide la "escalera" de calidades (ABR) según la resolución del original:
/// nunca se generan versiones más grandes que la fuente, porque solo gastarían disco y CPU.
class LadderPlanner {
public:
    static std::vector<Rendition> plan(int sourceHeight);
};

}  // namespace tecflix::streaming
