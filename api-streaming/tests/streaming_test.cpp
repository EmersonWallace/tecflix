#include <algorithm>
#include <fstream>
#include <catch2/catch_test_macros.hpp>

#include "ffmpeg_arguments.hpp"
#include "ladder_planner.hpp"
#include "process_runner.hpp"
#include "transcoder.hpp"

using namespace tecflix::streaming;

TEST_CASE("la escalera nunca supera la resolución de la fuente") {
    const auto ladder = LadderPlanner::plan(720);
    REQUIRE(ladder.size() == 4);
    REQUIRE(ladder.back().name == "720p");
}

TEST_CASE("una fuente diminuta aún genera una calidad") {
    const auto ladder = LadderPlanner::plan(100);
    REQUIRE(ladder.size() == 1);
    REQUIRE(ladder.front().name == "240p");
}

TEST_CASE("los argumentos DASH incluyen un mapa y escala por calidad") {
    const auto args = buildDashArguments("in.mp4", "out", LadderPlanner::plan(480), true);
    REQUIRE(std::count(args.begin(), args.end(), "0:v:0") == 3);
    REQUIRE(std::find(args.begin(), args.end(), "scale=-2:480") != args.end());
    REQUIRE(std::find(args.begin(), args.end(), "aac") != args.end());
    REQUIRE(args.back() == "out/manifest.mpd");
}

TEST_CASE("sin audio no se mapea ni se codifica audio") {
    const auto args = buildDashArguments("in.mp4", "out", LadderPlanner::plan(240), false);
    REQUIRE(std::find(args.begin(), args.end(), "0:a:0") == args.end());
    REQUIRE(std::find(args.begin(), args.end(), "id=0,streams=v") != args.end());
}

TEST_CASE("runProcess captura la salida y el código de salida") {
    const auto ok = runProcess({"echo", "hola"});
    REQUIRE(ok.exitCode == 0);
    REQUIRE(ok.output == "hola\n");
    REQUIRE(runProcess({"false"}).exitCode != 0);
    REQUIRE_THROWS(runProcess({"programa-que-no-existe-xyz"}));
    REQUIRE_THROWS(runProcess({}));
}

TEST_CASE("el transcodificador rechaza archivos que no son video") {
    const auto root = std::filesystem::temp_directory_path() / "tecflix_media_test";
    Transcoder transcoder(root);
    const auto fake = root / "fake.upload";
    std::ofstream(fake) << "esto no es un video";
    REQUIRE_THROWS(transcoder.transcode("0123456789abcdef0123456789abcdef", fake));
}
