// ops-gen — an operation catalog to its generated code and listings (mlibs.ops): the C++ partition
// (<dir>/<partition>.cppm, catalog.cppm by default) and the listings (<dir>/<product>.ops.json, .ops.md), with --js
// a page's interface (<product>.ops.js, .ops.d.ts), in the directory the catalog names beside it unless --out says
// otherwise.
import std;
import mcpplibs.cmdline;
import mcpplibs.cmdline.agent_skills;
import mcpplibs.os;
import mlibs.ops;

namespace {

std::string read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

}  // namespace

int main(int argc, char** argv) {
    using mcpplibs::cmdline::App, mcpplibs::cmdline::Arg, mcpplibs::cmdline::Option;
    auto app = App("ops-gen")
                         .description("An operation catalog to its C++ table, its tools' listing (JSON) and its reference (Markdown)")
                         .arg(Arg("file").required().help("<product>.ops.xdef.ts"))
                         .option(Option("out").takes_value().value_name("DIR").help("where the outputs go (default: where the catalog says, beside it)"))
                         .option(Option("js").help("also the page's interface: <product>.ops.js (bind(call), a method per operation) and its declarations, .ops.d.ts"))
                         .option(Option("check").help("write nothing; exit 1 when an output differs from what is on disk"));
    mcpplibs::cmdline::agent_skills::install_from_tree(app);  // each command's --agent-skill-doc, written from the tree (D-324)
    auto parsed = app.parse(argc, argv);
    if (!parsed) {
        if (!parsed.error().is_error()) return 0;  // --help
        std::println(std::cerr, "ops-gen: {}", parsed.error().message);
        return 2;
    }
    if (const auto answered = app.answer_flags(*parsed)) return *answered;
    const auto file = mcpplibs::os::fs::from_utf8(parsed->positional(0));
    const bool check = parsed->is_flag_set("check");
    auto catalog = mlibs::ops::read_catalog_file(file);
    if (!catalog) {
        for (const auto& problem : catalog.error()) std::println(std::cerr, "{}", problem);
        return 1;
    }
    const auto dir = parsed->value("out") ? mcpplibs::os::fs::from_utf8(*parsed->value("out")) : file.parent_path() / mcpplibs::os::fs::from_utf8(catalog->generated);
    std::vector<std::pair<std::filesystem::path, std::string>> outputs;
    const auto name = mcpplibs::os::fs::utf8(file.filename());
    if (!catalog->module.empty()) outputs.emplace_back(dir / mcpplibs::os::fs::from_utf8(catalog->partition + ".cppm"), mlibs::ops::emit_catalog_cpp(*catalog, name));
    outputs.emplace_back(dir / mcpplibs::os::fs::from_utf8(catalog->product + ".ops.json"), mlibs::ops::emit_catalog_json(*catalog));
    outputs.emplace_back(dir / mcpplibs::os::fs::from_utf8(catalog->product + ".ops.md"), mlibs::ops::emit_catalog_markdown(*catalog));
    if (parsed->is_flag_set("js")) {
        outputs.emplace_back(dir / mcpplibs::os::fs::from_utf8(catalog->product + ".ops.js"), mlibs::ops::emit_catalog_js(*catalog));
        outputs.emplace_back(dir / mcpplibs::os::fs::from_utf8(catalog->product + ".ops.d.ts"), mlibs::ops::emit_catalog_dts(*catalog));
    }
    std::size_t stale = 0, written = 0;
    for (const auto& [path, text] : outputs) {
        if (read(path) == text) continue;
        ++stale;
        if (check) {
            std::println(std::cerr, "{} is out of date", mcpplibs::os::fs::utf8(path));
            continue;
        }
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        std::ofstream(path, std::ios::binary) << text;
        ++written;
    }
    if (check && stale) {
        std::println(std::cerr, "{} generated file(s) are out of date; run: ops-gen {}", stale, mcpplibs::os::fs::utf8(file));
        return 1;
    }
    std::println("ops-gen: {} operations, {} tiers, {} file(s) {}", catalog->operations.size(), catalog->tiers.size(), check ? outputs.size() : written,
                 check ? "checked" : "written");
    return 0;
}
