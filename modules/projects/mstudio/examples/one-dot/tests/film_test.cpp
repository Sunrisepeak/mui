// One Dot read and drawn without a window: both films hold what they say, a moment gives the same picture whenever it is
// asked for, and the story is in the pictures — the word dark, one light near it, then the word lit and the sea with it.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.image;
import mlibs.json;
import mlibs.testing;
import meng.cli;
import mlibs.quote;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;

namespace {

// The project's directory: this file's package.
std::filesystem::path project() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path(); }

struct Asked {
    std::optional<mlibs::json::Document> data;
    std::string error;
    int code = 1;
};
Asked ask(const std::string& request) {
    const auto films = meng::cli::films();
    meng::agent::SubjectSession session(std::vector<meng::agent::Subject*>{films.get()});
    Asked asked;
    for (const std::string& record : meng::agent::answer_to(session, request, std::chrono::minutes(10)).records) {
        auto read = mlibs::json::Document::parse(record, "record");
        if (!read) continue;
        const auto kind = read->root()["kind"].text();
        if (kind == "error") asked.error = read->root()["text"].text().value_or("");
        if (kind == "result") asked.code = static_cast<int>(read->root()["exitCode"].integer().value_or(1));
        if (kind == "data") asked.data.emplace(std::move(*read));
    }
    return asked;
}

std::string quoted(const std::filesystem::path& path) { return mlibs::quote::json(os::fs::utf8(path)); }

// A moment of the film, small: the part of its pixels that are lit, and how light the picture is.
struct Seen {
    std::string bytes;
    double light = 0, warm = 0;  // 0 … 1: all of it; its red over its blue
};
Seen moment(double seconds, const std::filesystem::path& out) {
    const auto asked = ask(std::format(R"({{"op":"video.still","file":{},"at":{},"size":"240x100","out":{}}})", quoted(project() / "src" / "film.ts"), seconds, quoted(out)));
    expect(fatal(eq(asked.code, 0))) << seconds << ": " << asked.error;
    const auto picture = mlibs::image::load(out);
    expect(fatal(picture.has_value()));
    Seen seen{.bytes = os::fs::read(out).value_or("")};
    double red = 0, blue = 0;
    for (int row = 0; row < picture->height; ++row)
        for (int column = 0; column < picture->width; ++column) {
            const auto* pixel = picture->row(row).data() + column * 4;
            red += pixel[0], blue += pixel[2];
            seen.light += (pixel[0] + pixel[1] + pixel[2]) / 765.0;
        }
    seen.light /= picture->width * picture->height;
    seen.warm = red / std::max(blue, 1.0);
    return seen;
}

}  // namespace

UTest cases{"one_dot", [] {
    "both films read whole: every shot, the bank, the cues, the music"_test = [] {
        const auto film = ask(std::format(R"({{"op":"video.check","file":{}}})", quoted(project() / "src" / "film.ts")));
        expect(fatal(eq(film.code, 0))) << film.error;
        const auto told = film.data->root()["data"];
        expect(told["width"].integer() == 1920 && told["height"].integer() == 804 && told["fps"].text() == "24" && told["frames_from"]["cut"].size() == 12u);
        expect(told["seconds"].number().value_or(0) > 60 && told["seconds"].number().value_or(0) < 66) << "about a minute";
        const auto teaser = ask(std::format(R"({{"op":"video.check","file":{}}})", quoted(project() / "src" / "teaser.ts")));
        expect(teaser.code == 0 && std::abs(teaser.data->root()["data"]["seconds"].number().value_or(0) - 15.3) < 0.5) << teaser.error;
    };

    "the story in the pictures: a dark word, one light, the word lit; a moment is the same whenever it is asked for"_test = [] {
        const auto dir = mlibs::testing::scratch_dir("one-dot");
        const Seen walks = moment(20, dir / "walks.png"), looks_up = moment(31.5, dir / "looks-up.png"), lit = moment(46, dir / "lit.png");
        std::println("    walking {:.3f} light, looking up {:.3f}, the word lit {:.3f}", walks.light, looks_up.light, lit.light);
        expect(walks.light > 0.01) << "someone walks in the light of what they carry";
        expect(lit.light > 2 * looks_up.light) << "the word and the sea are lit when the dot is in its place";
        const Seen again = moment(20, dir / "again.png");
        expect(!walks.bytes.empty() && walks.bytes == again.bytes) << "the same moment, the same bytes";
    };
}};
