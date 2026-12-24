module mlibs.build.embed;

import std;
import mcpp;
import mlibs.build.plan;

namespace mlibs::build {

std::vector<edge> plan_embed(const embed_options& opt) {
    const std::string root = mcpp::manifest_dir();
    const std::string xdef = tool("mlibs.xdef.tool", "xdef");
    if (root.empty() || opt.module.empty() || opt.suffix.empty() || opt.tag.empty() || xdef.empty()) {
        std::println(std::cerr, "mlibs.build.embed: embed() runs from build.mcpp, with a module, a suffix and a tag, and xdef built for the build");
        return {};
    }
    const std::string ns = opt.ns.empty() ? namespace_of(opt.module) : opt.ns;
    const std::string out = utf8(std::filesystem::path(opt.out_dir) / opt.subdir);
    std::vector<edge> edges;
    for (const auto& file : opt.left_out ? std::vector<std::filesystem::path>{} : files_ending(std::filesystem::path(root) / opt.dir, opt.suffix)) {
        std::string stem = utf8(file.filename());
        stem = stem.substr(0, stem.size() - opt.suffix.size());
        for (char& c : stem)
            if (c == '-' || c == '.') c = '_';
        const std::string name = stem + "_" + opt.tag;
        edge one;
        one.id = std::format("embed:{}:{}", opt.tag, stem);
        one.description = std::format("{} {} → {}.cppm ({})", opt.tag, utf8(file.filename()), name, opt.module);
        one.command = {xdef, "embed", utf8(file), "--module", opt.module, "--namespace", ns, "--name", name, "--out", out};
        if (opt.evaluated) one.command.push_back("--evaluated");
        one.inputs = {utf8(file), xdef};
        one.outputs = {out + "/" + name + ".cppm"};
        one.provides = {opt.module + ":" + name};
        one.imports = {"std"};
        edges.push_back(std::move(one));
    }
    // And, asked for, one table of them all, `<module>:<tag>_files`: (the file's name, its text).
    if (opt.index && (!edges.empty() || opt.left_out)) {
        edge index;
        index.id = std::format("embed:{}:index", opt.tag);
        index.description = std::format("{} files → {}_files.cppm ({})", opt.tag, opt.tag, opt.module);
        index.command = {xdef, "embed-index", "--module", opt.module, "--namespace", ns, "--name", opt.tag + "_files", "--out", out};
        index.inputs = {xdef};
        index.imports = {"std"};
        for (const edge& one : edges) {
            const std::string part = one.provides.front().substr(opt.module.size() + 1);
            // What is evaluated is carried as its snapshot, and found by that name.
            std::string file = utf8(std::filesystem::path(one.inputs.front()).filename());
            if (opt.evaluated || file.ends_with(".xdef.ts")) file = file.substr(0, file.size() - 3) + ".json";
            index.command.push_back(file + "=" + part);
            index.inputs.push_back(one.inputs.front());
            index.imports.push_back(one.provides.front());
        }
        index.outputs = {out + "/" + opt.tag + "_files.cppm"};
        index.provides = {opt.module + ":" + opt.tag + "_files"};
        edges.push_back(std::move(index));
    }
    return edges;
}

bool embed(embed_options opt) {
    mcpp::rerun_if_changed_glob((opt.dir + "/**").c_str());
    if (opt.suffix.ends_with(".xdef.ts") && !opt.evaluated) {
        std::println(std::cerr, "mlibs.build.embed: {} files are data modules: their owner's build plugin carries them, evaluated with its kinds", opt.suffix);
        return false;
    }
    auto edges = plan_embed(opt);
    if (edges.empty()) {
        if (opt.left_out) return true;  // nothing asked for
        std::println(std::cerr, "mlibs.build.embed: no {} file in {}/", opt.suffix, opt.dir);
        return false;
    }
    return submit(edges);
}

namespace {

// A file's bytes as string literals, a line each: what is not printable ASCII as three octal digits, a `?` too (no
// trigraph). Whatever the file holds, the literal is those bytes.
std::string literal(std::string_view bytes) {
    std::string out;
    std::size_t line = 0;
    const auto close = [&] {
        out += "\"\n";
        line = 0;
    };
    for (const char letter : bytes) {
        if (line == 0) out += "        \"", line = 9;
        const auto byte = static_cast<unsigned char>(letter);
        if (letter == '\n') {
            out += "\\n";
            close();
            continue;
        }
        if (letter == '"' || letter == '\\') out += {'\\', letter}, line += 2;
        else if (byte >= 0x20 && byte < 0x7f && letter != '?') out += letter, ++line;
        else out += std::format("\\{:03o}", byte), line += 4;
        if (line > 2000) close();
    }
    if (line) close();
    return out.empty() ? std::string("        \"\"\n") : out;
}

}  // namespace

bool embed_tree(const tree_options& options) {
    const std::filesystem::path root = std::filesystem::path(mcpp::manifest_dir()) / options.dir;
    mcpp::rerun_if_changed_glob((options.dir + "/**").c_str());
    const auto left_out = [&](const std::filesystem::path& part) {
        const std::string name = utf8(part);
        return std::ranges::any_of(options.left_out, [&](const std::string& one) { return one.starts_with('*') ? name.ends_with(std::string_view(one).substr(1)) : name == one; });
    };
    std::map<std::string, std::string> files;
    for (const std::string& file : files_under(root)) {
        const std::filesystem::path below = std::filesystem::path(std::u8string(file.begin(), file.end())).lexically_relative(root);
        if (std::ranges::any_of(below, left_out)) continue;
        // (The glob tells of files come and gone, not of what one holds.)
        mcpp::rerun_if_changed((options.dir + "/" + generic_utf8(below)).c_str());
        std::ifstream input(root / below, std::ios::binary);
        files.emplace(generic_utf8(below), std::string(std::istreambuf_iterator<char>(input), {}));
    }
    if (files.empty()) {
        std::println(std::cerr, "mlibs.build.embed: no file to carry in {}", utf8(root));
        return false;
    }
    std::string text = std::format("// Generated by mlibs.build.embed from {}. Do not edit: change the files there.\nexport module {};\n\nimport std;\n\nexport namespace {} {{\n\n"
                                   "// The files by their path below the directory: a path, its bytes.\ninline constexpr std::array<std::pair<std::string_view, std::string_view>, {}> {}{{{{\n",
                                   options.dir, options.module, options.ns, files.size(), options.name);
    for (const auto& [name, bytes] : files) text += std::format("    {{\"{}\",\n     std::string_view(\n{}        , {})}},\n", name, literal(bytes), bytes.size());
    text += std::format("}}}};\n\n}}  // namespace {}\n", options.ns);
    std::string unit = options.module;
    std::ranges::replace(unit, '.', '/');
    std::ranges::replace(unit, ':', '_');
    const std::filesystem::path file = std::filesystem::path(mcpp::out_dir()) / (unit + ".cppm");
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    std::string old;
    if (std::ifstream input(file, std::ios::binary); input) old.assign(std::istreambuf_iterator<char>(input), {});
    if (old != text) {
        std::ofstream output(file, std::ios::binary | std::ios::trunc);
        output << text;
        if (!output) {
            std::println(std::cerr, "mlibs.build.embed: could not write {}", utf8(file));
            return false;
        }
    }
    mcpp::generated(utf8(file).c_str());
    return true;
}

}  // namespace mlibs::build
