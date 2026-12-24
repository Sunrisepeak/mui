// What a design changed, as elements (omui.ui.base:changes; LD4, D-469): the mark says nothing
// where nothing changed and `+n −m` where something did; the card lists the latest steps; the view
// follows the newest until a step is chosen, filters by participant, offers taking back and showing
// where, is read by its labels, and fits 320 to 1600 wide.
import std;
import mlibs.text.harfbuzz;
import mlibs.i18n;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import meng.agent;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection all = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return all;
}

DesignStep step_of(std::uint64_t id, std::string who, std::string say, std::string before,
                   std::string after) {
    auto hunks = meng::agent::text_hunks(before, after);
    const auto counts = meng::agent::line_counts(hunks);
    const std::size_t line = hunks.empty() ? 1 : hunks.front().line;
    return {.id = id,
            .who = std::move(who),
            .say = std::move(say),
            .path = "ui/app.ts",
            .line = line,
            .added = counts.added,
            .removed = counts.removed,
            .hunks = std::move(hunks),
            .node = "main/save",
            .at = static_cast<double>(id)};
}

DesignChanges three_steps() {
    DesignChanges out;
    out.steps = {step_of(1, "agent:ada", "A warmer header", "const title = \"Plans\";\n",
                         "const title = \"Plans and prices\";\n"),
                 step_of(2, "agent:ben", "Yearly is the usual choice", "  period: \"monthly\",\n",
                         "  period: \"yearly\",\n  saving: true,\n"),
                 step_of(3, "agent:ada", "Room for its words", "button({ id: \"save\" })\n",
                         "button({ id: \"save\", width: 140 })\n")};
    out.added = 4;
    out.removed = 3;
    return out;
}

// Settled, and one frame more: a node that left is dropped from the tree at the frame after its
// leaving ends.
void rest(Headless& host) {
    host.settle();
    host.step();
}

std::string name_of(Headless& host, std::string_view id) {
    auto node = host.tree().node(id);
    return node ? node->name : std::string("<none>");
}

bool shown(Headless& host, std::string_view id) {
    return host.tree().node(id).has_value();
}

// Every node the tree says, a line each: its id, name and value.
std::string tree_of(Headless& host) {
    std::string out;
    for (const auto& node : host.tree().snapshot().nodes)
        out += std::format("{} [{}] {}\n", node.id, node.name,
                           node.value.is_null() ? std::string() : node.value.json());
    return out;
}

}  // namespace

static UTest cases{
    "ui.base.changes", [] {
        register_base_components();

        "the mark: nothing at all where nothing changed; the icon and +n −m, a button said in words, where something did"_test =
            [] {
                Headless h(HeadlessOptions{.size = {320, 120}, .fonts = &fonts()});
                Signal<DesignChanges> model;
                int pressed = 0;
                h.mount("main",
                        row({.id = "bar", .padding = 8},
                            {changes_mark({.model = model, .on_press = [&] { ++pressed; }})}));
                h.settle();
                expect(!shown(h, "main/changes")) << tree_of(h);
                model.set(three_steps());
                h.settle();
                expect(shown(h, "main/changes")) << tree_of(h);
                expect(eq(name_of(h, "main/changes"),
                          std::string("Changes: lines added 4, removed 3")))
                    << tree_of(h);
                expect(h.click("main/changes") && pressed == 1);
                h.focus_next();
                h.key(Key::enter);
                h.settle();
                expect(eq(pressed, 2)) << "from the keyboard too";
                model.set(DesignChanges{});
                rest(h);
                expect(!shown(h, "main/changes"));
            };

        "the card: at most twelve steps, newest first — whose, the words, file:line, their lines"_test =
            [] {
                Headless h(HeadlessOptions{.size = {360, 900}, .fonts = &fonts()});
                Signal<DesignChanges> model;
                h.mount("main",
                        column({.id = "page", .padding = 8}, {changes_card({.model = model})}));
                h.settle();
                expect(tree_of(h).contains("Nothing changed since the last save")) << tree_of(h);
                DesignChanges many;
                for (std::uint64_t id = 1; id <= 15; ++id)
                    many.steps.push_back(
                        step_of(id, "agent:ada", std::format("Step number {}", id), "a\n", "b\n"));
                many.added = 1, many.removed = 1;
                model.set(many);
                h.settle();
                const std::string said = tree_of(h);
                expect(said.contains("ada: Step number 15, ui/app.ts line 1, added 1, removed 1"))
                    << said;
                expect(said.contains("Step number 4") && !said.contains("Step number 3,") &&
                       said.contains("and 3 earlier"))
                    << said;
                expect(said.find("Step number 15") < said.find("Step number 14")) << "newest first";
            };

        "the view: it follows the newest until a step is chosen, and back; whose steps; take back and show where; lines by label"_test =
            [] {
                Headless h(HeadlessOptions{.size = {900, 600}, .fonts = &fonts()});
                Signal<DesignChanges> model{three_steps()};
                Signal<ChangesShown> chosen;
                std::vector<std::uint64_t> taken, pointed;
                h.mount("main",
                        changes_view(
                            {.model = model,
                             .shown = chosen,
                             .take_back = [&](std::uint64_t id) { taken.push_back(id); },
                             .show_where = [&](std::uint64_t id) { pointed.push_back(id); }}));
                h.settle();
                const std::string detail = "main/panes/detail";
                const std::string list = "main/panes/list";
                expect(eq(name_of(h, detail + "/words"), std::string("Room for its words")))
                    << tree_of(h);
                expect(tree_of(h).contains("Added, line 1: button({ id: \"save\", width: 140 })") &&
                       tree_of(h).contains("Removed, line 1: button({ id: \"save\" })"))
                    << tree_of(h);
                expect(!shown(h, "main/head/follow")) << "following already";

                expect(h.click(list + "/step-1")) << tree_of(h);
                h.settle();
                expect(eq(name_of(h, detail + "/words"), std::string("A warmer header")));
                DesignChanges more = model.peek();
                more.steps.push_back(step_of(4, "agent:ben", "A quieter footer", "x\n", "y\n"));
                model.set(more);
                h.settle();
                expect(eq(name_of(h, detail + "/words"), std::string("A warmer header")))
                    << "a chosen step stays";
                expect(h.click(detail + "/actions/take-back") &&
                       h.click(detail + "/actions/show-where"));
                expect(taken == std::vector<std::uint64_t>{1} &&
                       pointed == std::vector<std::uint64_t>{1});
                expect(h.click("main/head/follow")) << tree_of(h);
                h.settle();
                expect(eq(name_of(h, detail + "/words"), std::string("A quieter footer")));

                // One participant's only.
                expect(h.click("main/head/who/agent:ada")) << tree_of(h);
                rest(h);
                expect(shown(h, list + "/step-1") && shown(h, list + "/step-3") &&
                       !shown(h, list + "/step-2") && !shown(h, list + "/step-4"))
                    << tree_of(h);
                expect(eq(name_of(h, detail + "/words"), std::string("Room for its words")))
                    << "the newest of theirs";

                // From the keyboard: a step is reached by Tab and chosen by Enter.
                chosen.set({});
                h.settle();
                bool reached = false;
                for (int presses = 0; presses < 24 && !reached; ++presses) {
                    h.focus_next();
                    h.key(Key::enter);
                    h.settle();
                    reached = chosen.peek().chosen == 1;
                }
                expect(reached) << tree_of(h);
            };

        "narrow and wide, light and dark, English and Chinese: the panes stack below 560, stand side by side above, and keep inside"_test =
            [] {
                const auto dir = scratch_dir("ui-changes");
                std::filesystem::create_directories(dir);
                for (const auto& [width, scale] :
                     {std::pair{320.0f, 1.0f}, std::pair{320.0f, 2.0f}, std::pair{900.0f, 1.0f},
                      std::pair{900.0f, 2.0f}, std::pair{1600.0f, 1.0f}})
                    for (const bool dark : {false, true}) {
                        Headless h(
                            HeadlessOptions{.size = {width, 620},
                                            .scale = scale,
                                            .theme = dark ? Theme::dark_theme() : Theme::light(),
                                            .fonts = &fonts()});
                        Signal<DesignChanges> model{three_steps()};
                        Signal<ChangesShown> chosen{ChangesShown{.chosen = 2}};
                        h.mount("main", changes_view({.model = model,
                                                      .shown = chosen,
                                                      .take_back = [](std::uint64_t) {},
                                                      .show_where = [](std::uint64_t) {}}));
                        h.settle();
                        const Rect list =
                            h.runtime().screen_bounds(h.runtime().find("main/panes/list"));
                        const Rect detail =
                            h.runtime().screen_bounds(h.runtime().find("main/panes/detail"));
                        if (width < 560)
                            expect(detail.y >= list.y + list.height)
                                << std::format("stacked at {}", width);
                        else
                            expect(detail.x >= list.x + list.width &&
                                   std::abs(detail.y - list.y) < 1)
                                << std::format("side by side at {}: {} {} {}", width, list.x,
                                               list.width, detail.x);
                        expect(list.x >= 0 && detail.x + detail.width <= width + 0.5f &&
                               detail.height > 100)
                            << std::format("inside at {}: {}+{} by {}", width, detail.x,
                                           detail.width, detail.height);
                        expect(h.save_png(dir / std::format("view-{}-{}x-{}.png",
                                                            static_cast<int>(width),
                                                            static_cast<int>(scale),
                                                            dark ? "dark" : "light"))
                                   .has_value());
                    }
                for (const float scale : {1.0f, 2.0f})
                    for (const bool dark : {false, true}) {
                        Headless h(
                            HeadlessOptions{.size = {360, 420},
                                            .scale = scale,
                                            .theme = dark ? Theme::dark_theme() : Theme::light(),
                                            .fonts = &fonts()});
                        Signal<DesignChanges> model{three_steps()};
                        h.mount("main", column({.id = "page",
                                                .padding = 12,
                                                .gap = 12,
                                                .align = "start",
                                                .background = "background"},
                                               {changes_mark({.model = model}),
                                                changes_card({.model = model})}));
                        h.settle();
                        expect(h.save_png(dir / std::format("mark-card-{}x-{}.png",
                                                            static_cast<int>(scale),
                                                            dark ? "dark" : "light"))
                                   .has_value());
                    }
                // Chinese, while this view is up; then as it was.
                const auto before = languages().requested();
                Headless h(HeadlessOptions{.size = {900, 620}, .fonts = &fonts()});
                Signal<DesignChanges> model{three_steps()};
                Signal<ChangesShown> chosen;
                h.mount("main",
                        changes_view(
                            {.model = model, .shown = chosen, .take_back = [](std::uint64_t) {}}));
                languages().request({*mlibs::i18n::Locale::parse("zh-CN")});
                h.settle();
                expect(tree_of(h).contains("撤回") && tree_of(h).contains("增加，第 1 行"))
                    << tree_of(h);
                expect(h.save_png(dir / "view-900-zh.png").has_value());
                languages().request(before);
            };
        "the steps of a design: each change a step with its lines, named by its commit, taken back alone, dropped with its file"_test =
            [] {
                omui::DesignSteps steps;
                const std::string was = "one\nmid\ntwo\n", then = "ONE\nmid\ntwo\n",
                                  now = "ONE\nmid\nTWO\n";
                steps.record("agent:ada", "the title", "a.ts", was, then, "main/title", 1);
                steps.record("agent:ben", "the end", "a.ts", then, now, "", 2);
                steps.record("agent:ben", "nothing", "a.ts", now, now, "", 3);
                expect(fatal(steps.all().size() == 2));
                steps.named("c2", "");
                expect(eq(steps.all()[0].commit, std::string("c2")));
                expect(eq(steps.all()[1].say, std::string("the end")));
                const std::uint64_t first = steps.all()[0].id;
                const auto without = steps.without(first, now);
                expect(fatal(without.has_value()));
                expect(eq(*without, std::string("one\nmid\nTWO\n")));
                expect(!steps.without(first, "1\nmid\nTWO\n").has_value())
                    << "later changes in the same lines";
                expect(!steps.without(99, now).has_value());
                expect(steps.find(first) != nullptr && steps.find(99) == nullptr);
                steps.drop("a.ts");
                expect(steps.all().empty() && steps.find(first) == nullptr);
                steps.record("person", "again", "a.ts", was, then, "", 4);
                steps.clear();
                expect(steps.all().empty());
            };
    }};
