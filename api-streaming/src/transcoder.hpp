#pragma once
#include <filesystem>
#include <string>
#include <vector>

#include "ladder_planner.hpp"
#include "tecflix/common/metric_sink.hpp"

namespace tecflix::streaming {

struct TranscodeResult {
    double durationSeconds = 0;
    std::vector<Rendition> renditions;
};

/// Convierte un video subido en un paquete DASH (manifest.mpd + segmentos) dentro de mediaRoot/<id>/.
class Transcoder {
public:
    explicit Transcoder(std::filesystem::path mediaRoot, common::MetricSink* sink = nullptr);

    TranscodeResult transcode(const std::string& videoId, const std::filesystem::path& source) const;
    std::filesystem::path directoryFor(const std::string& videoId) const { return mediaRoot_ / videoId; }
    void discard(const std::string& videoId) const;

private:
    int probeHeight(const std::filesystem::path& source) const;
    double probeDuration(const std::filesystem::path& source) const;
    bool probeHasAudio(const std::filesystem::path& source) const;

    std::filesystem::path mediaRoot_;
    common::NullMetricSink nullSink_;
    common::MetricSink* sink_;
};

}  // namespace tecflix::streaming
