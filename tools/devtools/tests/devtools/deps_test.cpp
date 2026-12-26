// mlibs.devtools.deps: a manifest's dependency sources rewritten line by line (the export's, design 2026-12-17 §6) —
// the key as written, the member's own fields and its comment kept; an inherited entry read as the build reads it;
// a root table's keys quoted where a parent is beside them.
import std;
import tomlplusplus;
import mcpplibs.mtest;
import mlibs.devtools.deps;

using namespace mcpplibs::mtest;
namespace deps = mlibs::devtools::deps;

namespace {

constexpr std::string_view manifest = R"([package]
name = "core"

[dependencies]
mlibs.math  = { path = "../../../../base/math" }  # its numbers
"mlibs.text.fonts" = { path = "../../../content/text/fonts", features = ["han"] }
omui.view.workspace = true
mcpplibs.os = "0.4.14"

[build-dependencies]
omui.build = { path = "../../../../mcpp/build", host-module = true }
)";

// A lower repository's packages by git and rev; everything else kept.
std::optional<std::string> to_git(const std::string& name, const toml::node&) {
    if (name.starts_with("mlibs.") || name == "omui.view" || name == "omui.build") return std::string(R"(git = "https://example.org/r", rev = "abc123")");
    return std::nullopt;
}

}  // namespace

static UTest cases{"devtools.deps", [] {
    "a dependency's source rewritten: its key as written, its own fields and its comment kept"_test = [] {
        const auto done = deps::rewrite(manifest, to_git);
        expect(done.has_value()) << (done ? "" : done.error());
        if (!done) return;
        expect(done->text.contains(R"(mlibs.math = { git = "https://example.org/r", rev = "abc123" }  # its numbers)")) << done->text;
        expect(done->text.contains(R"("mlibs.text.fonts" = { git = "https://example.org/r", rev = "abc123", features = ["han"] })")) << done->text;
        expect(done->text.contains(R"(omui.view = { git = "https://example.org/r", rev = "abc123" })")) << done->text;
        expect(done->text.contains(R"(omui.build = { git = "https://example.org/r", rev = "abc123", host-module = true })")) << done->text;
        expect(done->text.contains(R"(mcpplibs.os = "0.4.14")")) << "kept: " << done->text;
        expect(eq(done->changed.size(), std::size_t{4}));
        expect(static_cast<bool>(toml::parse(done->text)["dependencies"]["mlibs"]["math"]["git"])) << "the result reads back as TOML";
    };

    "an inherited entry is read as the build reads it: the root's source, the path made the member's"_test = [] {
        auto member = toml::parse("[dependencies]\nmlibs.math = { workspace = true, features = [\"x\"] }\nmlibs.none.workspace = true\n");
        const auto root = toml::parse("[workspace]\nmembers = []\n[workspace.dependencies]\nmlibs.math = { path = \"modules/base/math\" }\n");
        const auto found = deps::resolve(member, "modules/projects/omui/modules/agent", root);
        expect(eq(found.answered.size(), std::size_t{1}) && eq(found.missing.size(), std::size_t{1}));
        expect(member["dependencies"]["mlibs"]["math"]["path"].value_or(std::string{}) == "../../../../base/math");
        expect(static_cast<bool>(member["dependencies"]["mlibs"]["math"]["features"])) << "the member's own fields kept";
    };

    "a root table: keys in order, a child quoted beside its parent"_test = [] {
        const auto text = deps::table_text({{"mlibs.text", R"({ path = "a" })"}, {"mlibs.text.fonts", R"({ path = "b" })"}, {"zz", R"("1.0")"}});
        expect(text.contains("\nmlibs.text ") && text.contains("\n\"mlibs.text.fonts\" = ")) << text;
        expect(static_cast<bool>(toml::parse(text)["workspace"]["dependencies"]["mlibs.text.fonts"])) << text;
    };
}};
