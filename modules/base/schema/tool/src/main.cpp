// schema-gen — a schema's declaration to its generated code (mlibs.schema.tool): the C++ partition `<module>:schema`
// in the directory it names and the TypeScript declarations beside it; `--check` writes nothing and says what differs.
import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import mcpplibs.os;
import mlibs.schema.tool;

namespace {

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

}  // namespace

int main(int argc, char** argv) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Arg, mcpplibs::cmdline::Option;
    auto app = App("schema-gen")
                   .description("A schema's declaration to its C++ structs and tables and its TypeScript declarations")
                   .arg(Arg("file").required().help("<name>.schema.xdef.ts"))
                   .option(Option("check").help("write nothing; exit 1 when an output differs from what is on disk"));
    mcpplibs::cmdline::agent_skills::install_from_tree(app);  // each command's --agent-skill-doc, written from the tree (D-324)
    auto parsed = app.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;  // --help
        std::println(std::cerr, "schema-gen: {}", parsed.error().message);
        return 2;
    }
    if (const auto answered = app.answer_flags(*parsed)) return *answered;
    const auto file = mcpplibs::os::fs::from_utf8(parsed->positional(0));
    const bool check = parsed->is_flag_set("check");
    auto schema = mlibs::schema::tool::read_file(file);
    if (!schema) {
        for (const auto& problem : schema.error()) std::println(std::cerr, "{}", problem);
        return 1;
    }
    std::size_t stale = 0;
    const auto files = mlibs::schema::tool::outputs(*schema, file);
    for (const auto& [path, text] : files) {
        if (read(path) == text) continue;
        ++stale;
        if (check) {
            std::println(std::cerr, "{} is out of date", mcpplibs::os::fs::utf8(path));
            continue;
        }
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        std::ofstream(path, std::ios::binary) << text;
    }
    if (check && stale) {
        std::println(std::cerr, "{} generated file(s) are out of date; run: schema-gen {}", stale, mcpplibs::os::fs::utf8(file));
        return 1;
    }
    std::println("schema-gen: {} component(s), {} file(s) {}", schema->components().size(), check ? files.size() : stale, check ? "checked" : "written");
    return 0;
}
