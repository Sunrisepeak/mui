// The example plugins and the catalogue they are found in (the plan 2026-12-21's PL4): each example passes the suite
// beside the domains it requires; four packed, listed, found by a word and installed by name, the bytes and the publisher
// the catalogue's; one's state there when its project is opened again.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.cts;
import omui.core;
import mstudio;
import mstudio.cli;
import mstudio.editors;
import mstudio.plugin.cts;
import mstudio.project;

using namespace mcpplibs::mtest;
using omui::Value;

namespace {

namespace fs = std::filesystem;
namespace os = mcpplibs::os;

struct Ran {
    int code;
    std::string out, err;
};
Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    const auto code = mstudio::cli::run(args, out, err);
    return {code, out.str(), err.str()};
}
Value answer_of(const std::string& text) {
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);)
        if (auto value = omui::parse_json(line); value && value->get("kind") && value->get("kind")->as_string() == "data" && value->get("data")) return *value->get("data");
    return {};
}

const fs::path examples = fs::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / "examples" / "plugins";
constexpr std::array names{"contrast", "palette", "align", "audit"};
constexpr std::string_view publisher_seed = "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60";  // RFC 8032's first test key

}  // namespace

static UTest cases{"mstudio.plugins", [] {
    "each example passes the suite beside what it requires"_test = [] {
        mstudio::editors::register_components();
        for (const char* name : names) {
            const auto tally = mstudio::plugin::cts::check(examples / name, mstudio::cli::project_plugins());
            expect(tally.ok() && tally.count(mlibs::cts::Status::passed) >= 6u) << name << "\n" << mstudio::plugin::cts::report(tally, examples / name);
        }
    };

    "a catalogue: bundles listed with what each is and who published it, found by a word, installed by name — the bytes and the publisher it says, else refused"_test = [] {
        const fs::path root = fs::path(temp_dir()) / "shelf", project = root / "project";
        fs::create_directories(os::fs::extended(project));
        expect(fatal(os::fs::write(root / "key.hex", publisher_seed).has_value()));
        const std::string key = os::fs::utf8(root / "key.hex"), shelf = os::fs::utf8(root);
        for (const char* name : names) {
            const Ran packed = invoke({"mstudio", "pack", "--dir", os::fs::utf8(examples / name), "--out", os::fs::utf8(root / std::format("{}.bundle", name)), "--key", key});
            expect(fatal(eq(packed.code, 0))) << packed.out << packed.err;
        }
        const Ran indexed = invoke({"mstudio", "plugin", "index", "--dir", shelf});
        expect(fatal(eq(indexed.code, 0))) << indexed.out << indexed.err;
        expect(eq(answer_of(indexed.out).get("plugins")->as_int(), std::int64_t{4}));
        const Ran listed = invoke({"mstudio", "plugin", "list", "--from", shelf, "--q", "colours domain"});
        expect(fatal(eq(listed.code, 0))) << listed.err;
        expect(listed.out.contains(R"("content":"file")") && listed.out.contains(R"("name":"palette")") && !listed.out.contains(R"("name":"align")")) << listed.out;
        expect(listed.out.contains(R"("requires":["contrast@)")) << listed.out;
        // What palette requires is installed first: the catalogue says it.
        const std::string into = os::fs::utf8(project);
        mstudio::user_agreements_at(root / "user" / "agreed-plugins.json");  // never this machine's user's
        const Ran first = invoke({"mstudio", "install", "contrast", "--from", shelf, "--dir", into});
        expect(fatal(eq(first.code, 0))) << first.out << first.err;
        const Ran second = invoke({"mstudio", "install", "palette", "--from", shelf, "--dir", into});
        expect(fatal(eq(second.code, 0))) << second.out << second.err;
        const Ran mistyped = invoke({"mstudio", "install", "pallette", "--from", shelf, "--dir", into});
        expect(mistyped.code != 0 && (mistyped.out + mistyped.err).contains("no plugin `pallette`")) << mistyped.out << mistyped.err;
        // The bundle on the shelf is another's bytes now.
        expect(os::fs::write(root / "align.bundle", *os::fs::read(root / "audit.bundle")).has_value());
        const Ran swapped = invoke({"mstudio", "install", "align", "--from", shelf, "--dir", into});
        expect(swapped.code != 0 && (swapped.out + swapped.err).contains("not the bundle its catalogue lists")) << swapped.out << swapped.err;

        // Opened: a colour named; opened again, it is there. (Installed by the person, so theirs to run.)
        const auto open = [&] {
            auto opened = mstudio::Project::open({.directory = project, .domains = {mstudio::animation()}, .installed = {"contrast", "palette"}, .agreements = mstudio::user_agreements()});
            expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
            expect(fatal((*opened)->plugins().activate("palette").has_value())) << (*opened)->plugins().find("palette")->why;
            return std::move(*opened);
        };
        const auto colours = [](mstudio::Project& at) {
            std::string said;
            meng::agent::SubjectSession(at.plugins().subjects()).request(R"({"op":"palette.pairs"})", [&](std::string_view record) { said += record; });
            return said;
        };
        {
            const auto at = open();
            std::string said;
            meng::agent::SubjectSession(at->plugins().subjects()).request(R"({"op":"palette.set","name":"leaf","value":"#15803d"})", [&](std::string_view record) { said += record; });
            expect(said.contains("\"exitCode\":0")) << said;
            expect(eq(at->plugins().unsaved(), std::size_t{1}));
        }
        expect(fs::exists(os::fs::extended(project / ".mstudio" / "state" / "palette.json")));
        const auto again = open();
        expect(colours(*again).contains(R"("ink":"leaf")")) << colours(*again);
        expect(eq(again->plugins().unsaved(), std::size_t{0}));
    };
}};
