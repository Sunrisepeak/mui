// mstudio new | check | render (D-422): a film's project written in the standard layout reads without a finding and
// renders as it is; a problem in a module is said with its entry, and one in the layout with its rule; an entry nobody
// named is refused with those there are; a plugin through the same door.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mstudio.cli;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;

namespace {

struct Ran {
    int code;
    std::string out, err;
};
Ran invoke(std::vector<std::string> args) {
    std::ostringstream out, err;
    args.insert(args.begin(), "mstudio");
    const auto code = mstudio::cli::run(args, out, err);
    return {code, out.str(), err.str()};
}

// Outside this repository, whose root is a workspace: a project of a person's own.
struct Scratch {
    std::filesystem::path dir = std::filesystem::temp_directory_path() / std::format("mstudio-project-{}", std::random_device{}());
    ~Scratch() {
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    }
    [[nodiscard]] std::string at(std::string_view below) const { return os::fs::utf8(dir / os::fs::from_utf8(below)); }
    void change(std::string_view file, std::string_view from, std::string_view to) const {
        auto text = os::fs::read(at(file));
        expect(fatal(text.has_value())) << file;
        const auto found = text->find(from);
        expect(fatal(found != std::string::npos)) << from;
        text->replace(found, from.size(), to);
        expect(os::fs::write_atomic(at(file), *text).has_value());
    }
};

}  // namespace

static UTest cases{"mstudio.project_commands", [] {
    "a film's project: written, read, rendered; the same code gives the same bytes"_test = [] {
        const Scratch scratch;
        const Ran made = invoke({"new", "hello", "--dir", scratch.at("hello")});
        expect(fatal(eq(made.code, 0))) << made.out << made.err;
        for (const char* file : {"mcpp.toml", "README.md", "src/film.ts", "src/sounds.ts", "src/shots/greet.ts", "src/shots/leave.ts"})
            expect(std::filesystem::exists(scratch.dir / "hello" / file)) << file;
        const Ran again = invoke({"new", "hello", "--dir", scratch.at("hello")});
        expect(again.code != 0 && (again.out + again.err).contains("a directory of its own")) << again.out << again.err;

        const Ran read = invoke({"check", "--dir", scratch.at("hello/src")});  // from inside it as well
        expect(eq(read.code, 0) && read.out.contains(R"("entry":"film","ok":true)") && read.out.contains(R"("frames":)")) << read.out << read.err;

        const std::vector<std::string> small{"render", "--dir", scratch.at("hello"), "--size", "160x90"};
        const Ran first = invoke(small);
        expect(fatal(eq(first.code, 0))) << first.out << first.err;
        expect(std::filesystem::exists(scratch.dir / "hello" / "out" / "film.webm")) << "out/<entry>.webm in the project";
        const auto hash = [](const std::string& out) {
            const auto from = out.find("\"hash\":\"");
            return from == std::string::npos ? std::string() : out.substr(from, 24);
        };
        const Ran second = invoke(small);
        expect(!hash(first.out).empty() && hash(first.out) == hash(second.out)) << first.out;
    };

    "what is wrong is said where it is: in an entry's module, in the layout, an entry nobody named"_test = [] {
        const Scratch scratch;
        expect(fatal(eq(invoke({"new", "hello", "--dir", scratch.at("hello")}).code, 0)));
        scratch.change("hello/src/shots/leave.ts", "\"move_to\"", "\"moves_to\"");
        const Ran wrong = invoke({"check", "--dir", scratch.at("hello")});
        expect(wrong.code == 1 && wrong.out.contains(R"("entry":"film","ok":false)") && wrong.out.contains("moves_to")) << wrong.out << wrong.err;
        scratch.change("hello/src/shots/leave.ts", "\"moves_to\"", "\"move_to\"");

        std::filesystem::create_directories(scratch.dir / "hello" / "data");
        expect(os::fs::write_atomic(scratch.at("hello/data/more.ts"), "export const more = 1;\n").has_value());
        const Ran misplaced = invoke({"check", "--dir", scratch.at("hello")});
        expect(misplaced.code == 1 && misplaced.out.contains("general.layout") && misplaced.out.contains("data/more.ts")) << misplaced.out;

        const Ran nobody = invoke({"render", "trailer", "--dir", scratch.at("hello")});
        expect(nobody.code != 0 && (nobody.out + nobody.err).contains("film")) << "the entries there are: " << nobody.out << nobody.err;
    };

    "a plugin through the same door"_test = [] {
        const Scratch scratch;
        const Ran made = invoke({"new", "notes", "--kind", "plugin", "--dir", scratch.at("notes")});
        expect(eq(made.code, 0) && std::filesystem::exists(scratch.dir / "notes" / "notes.plugin.xdef.ts")) << made.out << made.err;
    };
}};
