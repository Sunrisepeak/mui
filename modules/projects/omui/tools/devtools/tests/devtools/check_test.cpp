// omui-devtools check: a template rendered as `mcpp new` renders one; the page script that compiles a shader
// partition's entries with the browser's compilers.
import std;
import mcpplibs.mtest;
import mcpplibs.os;
import mlibs.apart;
import omui.devtools.check;

using namespace mcpplibs::mtest;

static UTest render_cases{"devtools.check.render", [] {
    "a template's {{name}} replaced; other braces kept; a name without a value said"_test = [] {
        namespace check = omui::devtools::check;
        const std::map<std::string, std::string> values{{"project.name", "demo"}, {"self.version", "0.1.0"}};
        const auto done = check::render("[targets.{{project.name}}]\nv = \"{{self.version}}\"\nx = \"{{ Not A Name }}\" {{\n", values);
        expect(done.has_value() && eq(*done, std::string("[targets.demo]\nv = \"0.1.0\"\nx = \"{{ Not A Name }}\" {{\n"))) << done.value_or("");
        const auto missing = check::render("{{project.name}} {{template.package.name}}", values);
        expect(!missing.has_value() && missing.error() == "template.package.name");
    };
}};

static UTest shader_cases{"devtools.check.shaders", [] {
    "a shader partition's WGSL and ESSL entries, with each ESSL entry's stage, in the page's script"_test = [] {
        namespace check = omui::devtools::check;
        const auto scratch = std::filesystem::temp_directory_path() / "omui-devtools-shaders-test";
        std::filesystem::create_directories(scratch);
        const auto bytes = [](std::string_view text) {
            std::string out;
            for (const char c : text) out += std::format("0x{:02x}, ", static_cast<unsigned char>(c));
            return out;
        };
        std::ofstream(scratch / "pass_shaders.cppm") << "inline constexpr mlibs::rhi::ShaderDesc vs_main{\n    .stage = mlibs::rhi::Stage::vertex,\n};\n"
                                                     << "inline constexpr std::array<std::byte, 11> vs_main_wgsl{" << bytes("fn vs() {}\n") << "};\n"
                                                     << "inline constexpr std::array<std::byte, 9> vs_main_essl{" << bytes("void m(){}") << "};\n"
                                                     << "inline constexpr std::array<std::byte, 30> fs_main_wgsl{" << bytes(mlibs::apart::mark("wgsl", 11) + "fn fs() {}\n") << "};\n"
                                                     << "inline constexpr std::array<std::byte, 2> other_spirv{0x01, 0x02};\n";
        const std::vector<std::filesystem::path> partitions{scratch / "pass_shaders.cppm"};
        const auto script = check::shader_check_script(partitions);
        std::filesystem::remove_all(scratch);
        expect(script.has_value()) << script.error_or("");
        if (!script) return;
        expect(script->contains(R"(var wgsl = {"pass_shaders:fs_main":"fn fs() {}\n","pass_shaders:vs_main":"fn vs() {}\n"};)")) << script->substr(0, 400);
        expect(script->contains(R"("pass_shaders:vs_main":{"code":"void m(){}","file":"pass_shaders","stage":"vertex"})")) << script->substr(0, 400);
        expect(script->contains(R"("pass_shaders:fs_main":"fn fs() {}\n")")) << "a marked text read after its mark (mlibs.apart, as mlibs.shader writes it)";
        expect(script->contains("2 WGSL and 1 ESSL entry points") && !script->contains("spirv"));
        expect(!check::shader_check_script(std::vector<std::filesystem::path>{}).has_value());
    };
}};
