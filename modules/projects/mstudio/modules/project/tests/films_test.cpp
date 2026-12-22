// A film among a project's assets (D-410): read and drawn by the engine's media kernel, which the assets do not know.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import meng.agent;
import meng.video;
import meng.video.webm;
import mstudio.project.films;

using namespace mcpplibs::mtest;
namespace video = meng::video;
namespace fs = std::filesystem;

namespace {

// The sync card as a WebM file: a second and a half at thirty a second, 160 by 90.
std::string card() {
    const video::Format format{.width = 160, .height = 90, .timing = {{30, 1}, 48000}, .frames = 45, .channels = 2};
    video::Card frames(format);
    video::MemoryOutput out;
    auto webm = video::webm_encoder("card.webm");
    std::array<video::Encoder*, 1> encoders{webm.get()};
    if (!video::encode(format, frames, video::card_track(format), encoders, out)) return {};
    const auto bytes = out.bytes("card.webm");
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

}  // namespace

static UTest cases{"mstudio.project.films", [] {
    "imported: its size, length, frames and rate in its facts and its time; its picture at a moment; the same file one block"_test = [] {
        const fs::path where = fs::temp_directory_path() / std::format("mstudio-films-{}", std::random_device{}());
        const std::string film = card();
        expect(fatal(!film.empty()));
        fs::create_directories(where);
        for (const std::string_view name : {"one.webm", "two.webm"}) expect(mcpplibs::os::fs::write_atomic(where / name, film).has_value());
        expect(mcpplibs::os::fs::write_atomic(where / "broken.webm", film.substr(0, 40)).has_value() && mcpplibs::os::fs::write_atomic(where / "film.mp4", std::string("\0\0\0\x18" "ftypmp42", 12)).has_value());
        mstudio::assets::Assets kept(where, {mstudio::films()});
        meng::agent::SubjectSession session({&kept});
        const auto say = [&](std::string_view request) {
            std::string answer;
            session.request(request, [&](std::string_view record) { answer += record; });
            return answer;
        };
        for (const std::string_view name : {"one", "two"}) {
            const std::string answer = say(std::format(R"({{"op":"asset.import","file":"{}.webm","license":"CC0-1.0"}})", name));
            expect(answer.contains(R"("exitCode":0)")) << answer;
        }
        const auto one = kept.find("one"), two = kept.find("two");
        expect(fatal(one && two));
        expect(one->kind == "video" && one->format == "video/webm" && one->origin.importer == "meng.video.webm@1" && one->hash == two->hash) << one->facts;
        expect(one->facts.contains(R"("width":160,"height":90)") && one->facts.contains(R"("frames":45)") && one->facts.contains(R"("frame_rate":30)")) << one->facts;
        const std::string time = say(R"({"op":"time","subject":"asset","at":"one"})");
        expect(time.contains(R"("duration":1.5)") && time.contains(R"("rate":30)")) << time;
        // Each moment the picture the whole reading has there.
        const auto whole = video::decode_webm(std::as_bytes(std::span(film)));
        expect(fatal(whole.has_value()));
        for (const auto& [at, frame] : {std::pair{0.0, 0uz}, std::pair{0.51, 15uz}, std::pair{1.49, 44uz}, std::pair{9.0, 44uz}}) {
            const auto picture = kept.preview({.asset = "one", .time = at});
            expect(fatal(picture.has_value())) << (picture ? "" : picture.error());
            const auto expected = video::to_rgba(whole->frames[frame]);
            expect(picture->width == 160 && std::ranges::equal(picture->bytes, expected.rgba, {}, [](char byte) { return static_cast<std::uint8_t>(byte); })) << at;
        }
        const std::string broken = say(R"({"op":"asset.import","file":"broken.webm","license":"CC0-1.0"})"), other = say(R"({"op":"asset.import","file":"film.mp4","license":"CC0-1.0"})");
        expect(broken.contains("the film does not read")) << broken;
        expect(other.contains("not a file imported here") && other.contains("a film (.webm: VP9)")) << other;
        std::error_code ignored;
        fs::remove_all(where, ignored);
    };
}};
