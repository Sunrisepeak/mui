// The record of the bar's design played again: every step leaves the bar's file as it left it then (its hash is in the
// record, and a step that differs ends the run), to the last; and the film over it reads.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.testing;
import mstudio.cli;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;

namespace {

std::filesystem::path project() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path(); }

struct Ran {
    int code;
    std::string said;
};
Ran run(std::vector<std::string> args) {
    std::ostringstream out, err;
    const int code = mstudio::cli::run(args, out, err);
    return {code, out.str() + err.str()};
}

}  // namespace

UTest cases{"status_bar.making", [] {
    "the two records play again to the files they were made with, to their ends"_test = [] {
        const std::string root = os::fs::utf8(project());
        for (const auto& [name, end] : {std::pair{"drawn", 327.5}, {"written", 76.0}}) {
            const auto picture = temp_dir() / "status-bar" / std::format("{}.png", name);
            std::filesystem::create_directories(picture.parent_path());
            const Ran ran = run({"mstudio", "work", "still", os::fs::utf8(project() / "data" / "making" / std::format("{}.requests.jsonl", name)), "--at", std::format("{}", end), "--dir", root, "--size",
                                 "1280x720", "--theme", "dark", "--device", "cpu", "--out", os::fs::utf8(picture)});
            expect(eq(ran.code, 0)) << name << ran.said;
            expect(std::filesystem::exists(picture)) << name;
        }
    };

    "the film over them reads: its shots, its two cuts, its words"_test = [] {
        const Ran ran = run({"mstudio", "check", os::fs::utf8(project())});
        expect(eq(ran.code, 0)) << ran.said;
    };
}};
