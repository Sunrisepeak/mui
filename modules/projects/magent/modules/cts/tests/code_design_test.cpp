// A project's code as a design (meng.agent.documents.code), run through the design contract over a small project made
// in code.
import std;
import mcpplibs.mtest;
import meng.agent;
import meng.agent.cts;
import meng.agent.documents.code;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace code = meng::agent::documents::code;
namespace contract = meng::agent::cts;

namespace {

void write(const std::filesystem::path& path, std::string_view text) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::filesystem::path fresh(std::string_view name) {
    const auto directory = std::filesystem::temp_directory_path() / "agent-code-design" / name;
    std::filesystem::remove_all(directory);
    write(directory / "mcpp.toml", "[package]\nname = \"p\"\nversion = \"0.1.0\"\n\n[package.metadata.openmui.entries]\nthings = \"src/things.ts\"\n");
    write(directory / "src" / "things.ts", "import { sizes } from \"./sizes.ts\";\n\nexport default { kind: \"thing\", value: { width: sizes.a } };\n");
    write(directory / "src" / "sizes.ts", "export const sizes = { a: 2 };\n");
    return directory;
}

}  // namespace

static UTest cases{"meng.agent.documents.code.design", [] {
    contract::declare_design({.make = []() -> std::unique_ptr<agent::DesignSubject> {
                                  static int made = 0;
                                  return std::make_unique<code::Code>(
                                      std::make_shared<code::Project>(fresh(std::format("{}", ++made)), std::vector<mlibs::ts::NamedModule>{}));
                              },
                              .address = "src/sizes.ts",
                              .property = "text",
                              .value = agent::json_text("export const sizes = { a: 3 };\n")},
                             {.subject = "code"});
}};
