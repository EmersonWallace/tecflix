#include "transcoder.hpp"

#include <chrono>
#include <stdexcept>

#include "ffmpeg_arguments.hpp"
#include "process_runner.hpp"

namespace tecflix::streaming {

Transcoder::Transcoder(std::filesystem::path mediaRoot, common::MetricSink* sink)
    : mediaRoot_(std::move(mediaRoot)), sink_(sink != nullptr ? sink : &nullSink_) {
    std::filesystem::create_directories(mediaRoot_);
}

int Transcoder::probeHeight(const std::filesystem::path& source) const {
    const auto result = runProcess({"ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries",
                                    "stream=height", "-of", "csv=p=0", source.string()});
    if (result.exitCode != 0 || result.output.empty()) throw std::runtime_error("el archivo no contiene video válido");
    return std::stoi(result.output);
}

double Transcoder::probeDuration(const std::filesystem::path& source) const {
    const auto result = runProcess({"ffprobe", "-v", "error", "-show_entries", "format=duration", "-of",
                                    "csv=p=0", source.string()});
    return (result.exitCode == 0 && !result.output.empty()) ? std::stod(result.output) : 0.0;
}

bool Transcoder::probeHasAudio(const std::filesystem::path& source) const {
    const auto result = runProcess({"ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries",
                                    "stream=index", "-of", "csv=p=0", source.string()});
    return result.exitCode == 0 && !result.output.empty();
}

TranscodeResult Transcoder::transcode(const std::string& videoId, const std::filesystem::path& source) const {
    TranscodeResult result;
    result.renditions = LadderPlanner::plan(probeHeight(source));
    result.durationSeconds = probeDuration(source);

    const auto outputDirectory = directoryFor(videoId);
    std::filesystem::create_directories(outputDirectory);
    const auto args = buildDashArguments(source, outputDirectory, result.renditions, probeHasAudio(source));

    const auto started = std::chrono::steady_clock::now();
    const int exitCode = runProcess(args).exitCode;
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - started;
    sink_->observe("ffmpeg.transcode.seconds", elapsed.count());
    if (exitCode != 0) {
        discard(videoId);
        throw std::runtime_error("FFmpeg no pudo transcodificar el video");
    }
    return result;
}

void Transcoder::discard(const std::string& videoId) const {
    std::error_code ignored;
    std::filesystem::remove_all(directoryFor(videoId), ignored);
}

}  // namespace tecflix::streaming
