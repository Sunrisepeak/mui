// The organisation's page, driven without a window as an agent does: the architecture board holds every part of the
// engine, the progress board a row for every repository its facts (app/progress.ts) name, and the switch between them
// answers.
import std;
import mcpplibs.mtest;
import omui;
import omui.player;
import omui.entry.player;
import omui.lang.js;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

std::filesystem::path here() { return std::filesystem::path(std::source_location::current().file_name()).parent_path().parent_path(); }

std::string text_of(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

static UTest cases{"org.boards", [] {
    register_base_components();

    "the architecture's parts, then a row for each repository of the facts, the switch between them answering"_test = [] {
        auto manifest = read_manifest(here() / "mcpp.toml");
        expect(fatal(manifest.has_value())) << (manifest ? "" : manifest.error());
        Headless h(HeadlessOptions{.level = HeadlessLevel::pixels, .size = manifest->size, .app = manifest->id});
        player::Player app(h.runtime(), *manifest, {lang::js::typescript()}, {});
        expect(fatal(app.start().has_value()));
        const auto settle = [&] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (!app.idle() && std::chrono::steady_clock::now() < deadline) {
                (void)h.step();
                (void)lang::js::let_page_run();
            }
            h.settle();
        };
        settle();
        const auto shown = [&](std::string_view id) {
            return std::ranges::any_of(h.tree().snapshot().nodes, [&](const auto& node) { return node.id.ends_with(std::format("/{}", id)); });
        };
        for (const std::string_view part : {"site", "showcase", "mstudio", "oweb", "gongfu", "game", "omui", "bridge", "mrender", "hanim", "kernel", "mlibs", "mpal"})
            expect(shown(part)) << "the part " << part;
        const auto says = [&](std::string_view words) {
            return std::ranges::any_of(h.tree().snapshot().nodes, [&](const auto& node) { return node.name == words; });
        };
        expect(says("openmui") && says("openas") && says("One semantic tree, many renderings")) << "the standards and the one tree";

        // Every repository the facts name has its row on the progress board.
        const std::string facts = text_of(here() / "app" / "progress.ts");
        std::vector<std::string> names;
        static const std::regex named(R"re(\{ name: "([a-z]+)")re");
        for (std::sregex_iterator it(facts.begin(), facts.end(), named), end; it != end; ++it) names.push_back((*it)[1].str());
        expect(names.size() >= 11u) << facts.substr(0, 200);
        Invocation call;
        call.actor = {"agent", "test", {}};
        call.args = Value{}.set("value", Value(std::string("progress")));
        expect(eq(h.tree().act("main/switch/board", "set_value", call).exit_code().value_or(-1), std::int64_t{0})) << "the switch answers";
        settle();
        for (const auto& name : names) expect(shown(std::format("progress-{}", name))) << "the row of " << name;
        expect(!shown("plan")) << "one board at a time";
    };
}};
