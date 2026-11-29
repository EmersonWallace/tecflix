#include "ffmpeg_arguments.hpp"

namespace tecflix::streaming {

std::vector<std::string> buildDashArguments(const std::filesystem::path& input,
                                            const std::filesystem::path& outputDirectory,
                                            const std::vector<Rendition>& renditions, bool hasAudio) {
    std::vector<std::string> args = {"ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", input.string()};

    for (std::size_t i = 0; i < renditions.size(); ++i) {
        args.insert(args.end(), {"-map", "0:v:0"});
    }
    if (hasAudio) args.insert(args.end(), {"-map", "0:a:0"});

    for (std::size_t i = 0; i < renditions.size(); ++i) {
        const std::string index = std::to_string(i);
        args.insert(args.end(), {"-c:v:" + index, "libx264",
                                 "-b:v:" + index, std::to_string(renditions[i].videoKbps) + "k",
                                 "-filter:v:" + index, "scale=-2:" + std::to_string(renditions[i].height)});
    }
    // GOP fijo y sin detección de escena: los segmentos de todas las calidades quedan alineados.
    args.insert(args.end(), {"-preset", "veryfast", "-g", "96", "-keyint_min", "96", "-sc_threshold", "0"});
    if (hasAudio) args.insert(args.end(), {"-c:a", "aac", "-b:a", "128k"});

    args.insert(args.end(), {"-f", "dash", "-seg_duration", "4", "-use_template", "1", "-use_timeline", "1",
                             "-adaptation_sets", hasAudio ? "id=0,streams=v id=1,streams=a" : "id=0,streams=v",
                             (outputDirectory / "manifest.mpd").string()});
    return args;
}

}  // namespace tecflix::streaming
