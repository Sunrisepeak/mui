// A plugin's manifest (`plugin@1`): the design's example read from its declaration; every problem said where it is,
// with what was meant; what roles and tiers allow held (a service has no face, a domain names its protocol); version
// ranges as written.
import std;
import mlibs.json;
import mstudio;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

namespace {

const std::filesystem::path data = std::filesystem::path(__FILE__).parent_path() / "data";

std::string snapshot(std::string_view plugin) { return std::format(R"({{"$format":"plugin@1","plugin":{}}})", plugin); }

bool says(const std::vector<mlibs::json::Problem>& problems, std::string_view pointer, std::string_view words) {
    return std::ranges::any_of(problems, [&](const mlibs::json::Problem& problem) { return problem.at == pointer && (problem.message + problem.hint).contains(words); });
}

}  // namespace

static UTest cases{"mstudio.plugin", [] {
    "the design's example manifest, read from its declaration"_test = [] {
        const auto manifest = mstudio::load_manifest(data / "timeline.plugin.xdef.ts");
        expect(manifest.has_value()) << (manifest ? std::string() : mstudio::to_text(manifest.error()));
        if (!manifest) return;
        expect(manifest->name == "animation.timeline" && manifest->version == mstudio::Version{0, 1, 0});
        expect(manifest->role == mstudio::Role::view && manifest->tier == mstudio::Tier::script && manifest->has_face());
        expect(manifest->editors.size() == 1u && manifest->editors[0].opens == std::vector<std::string>{"timeline"});
        expect(manifest->panels.size() == 1u && manifest->panels[0].place == "right");
        expect(manifest->settings.size() == 1u && manifest->settings[0].type == "duration" && manifest->settings[0].value == "0.0166");
        expect(manifest->operations == std::vector<std::string>{"timeline.*"} && manifest->effects.size() == 2u);
        expect(manifest->requirements.size() == 1u && manifest->requirements[0].name == "hanim.design" && manifest->requirements[0].admits({0, 1, 4}));
    };

    "every problem where it is: a field mistyped named with the nearest, a wrong word with the set"_test = [] {
        const auto read = mstudio::read_manifest(snapshot(R"({"name":"Bad Name","version":"1.0","role":"viewer","tier":"script","entry":"main.ts","efects":["read"],"effects":["write"]})"), "bad.plugin.xdef.json");
        expect(!read.has_value());
        if (read) return;
        const auto& problems = read.error();
        expect(says(problems, "/plugin/name", "lowercase")) << mstudio::to_text(problems);
        expect(says(problems, "/plugin/version", "major.minor.patch"));
        expect(says(problems, "/plugin/role", "domain, view or service"));
        expect(says(problems, "/plugin/efects", "effects")) << "the nearest field";
        expect(says(problems, "/plugin/effects/0", "openas"));
        expect(std::ranges::all_of(problems, [](const mlibs::json::Problem& problem) { return problem.line > 0; })) << "each at its line";
    };

    "what roles and tiers allow: a service has no face, a view has one, a domain names its protocol"_test = [] {
        const auto service = mstudio::read_manifest(snapshot(R"({"name":"lottie.import","version":"0.1.0","role":"service","tier":"service","contributes":{"panels":[{"id":"p","view":"p.ts"}]}})"), "s");
        expect(!service && says(service.error(), "/plugin/contributes", "no face")) << (service ? "" : mstudio::to_text(service.error()));
        const auto view = mstudio::read_manifest(snapshot(R"({"name":"a.view","version":"0.1.0","role":"view","tier":"builtin"})"), "v");
        expect(!view && says(view.error(), "/plugin/role", "contributes an editor"));
        const auto domain = mstudio::read_manifest(snapshot(R"({"name":"hanim.design","version":"0.1.0","role":"domain","tier":"builtin"})"), "d");
        expect(!domain && says(domain.error(), "/plugin/design", "meng.agent.design@1"));
        const auto acts = mstudio::read_manifest(snapshot(R"({"name":"a.tool","version":"0.1.0","role":"service","tier":"builtin","contributes":{"acts":{"tool.run":"none"}}})"), "a");
        expect(acts && acts->acts.contains("tool.run") && !acts->has_face()) << (acts ? acts->acts : mstudio::to_text(acts.error()));
        const auto listed = mstudio::read_manifest(snapshot(R"({"name":"a.tool","version":"0.1.0","role":"service","tier":"builtin","contributes":{"acts":["tool.run"]}})"), "a");
        expect(!listed && says(listed.error(), "/plugin/contributes/acts", "a table"));
        // Its words, a key below its name in each language, an object a level of the key; English has every one.
        const auto tool = [&](std::string_view messages) { return mstudio::read_manifest(snapshot(std::format(R"({{"name":"a.tool","version":"0.1.0","role":"service","tier":"builtin","contributes":{{"messages":{}}}}})", messages)), "a.plugin.xdef.json"); };
        const auto spoken = tool(R"({"en":{"title":"Notes","editor":{"notes":"Notes"}},"zh-Hans":{"title":"便笺"}})");
        expect(fatal(spoken.has_value())) << (spoken ? "" : mstudio::to_text(spoken.error()));
        expect(spoken->messages.at("en").at("editor.notes") == "Notes" && spoken->messages.at("zh-Hans").at("title") == "便笺");
        const auto alone = tool(R"({"zh-Hans":{"title":"便笺"}})"), more = tool(R"({"en":{"title":"Notes"},"zh-Hans":{"name":"名"}})"), number = tool(R"({"en":{"title":3}})");
        expect(!alone && says(alone.error(), "/plugin/contributes/messages", "English among them"));
        expect(!more && says(more.error(), "/plugin/contributes/messages/zh-Hans", "`name`"));
        expect(!number && says(number.error(), "/plugin/contributes/messages/en/title", "a message is a text"));
        const auto wrong_format = mstudio::read_manifest(R"({"$format":"workbench@1","plugin":{}})", "f");
        expect(!wrong_format && says(wrong_format.error(), "", "plugin"));
    };

    "version ranges: ^ keeps the leftmost nonzero part, a version is itself, * is any"_test = [] {
        const mstudio::Requirement caret{.name = "x", .range = "^0.1"}, pinned{.name = "x", .range = "1.2.3"}, major{.name = "x", .range = "^1.2"}, any{.name = "x", .range = "*"};
        expect(caret.admits({0, 1, 0}) && caret.admits({0, 1, 9}) && !caret.admits({0, 2, 0}) && !caret.admits({1, 1, 0}));
        expect(pinned.admits({1, 2, 3}) && !pinned.admits({1, 2, 4}));
        expect(major.admits({1, 9, 0}) && !major.admits({1, 1, 9}) && !major.admits({2, 0, 0}));
        expect(any.admits({7, 0, 0}));
        expect(!mstudio::parse_version("1.2").has_value() && mstudio::parse_version("10.20.30") == mstudio::Version{10, 20, 30});
    };
}};
