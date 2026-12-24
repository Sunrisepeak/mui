// A row that folds in a window (openmui V-8, `overflow: fold`): what it has not the room for is left out whole in the
// very frame the window became smaller; More, there from then on, lists it, and a choice there is a press on the thing
// itself, which opens what it opens at More.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection made{mlibs::text::harfbuzz::shaper()};
        (void)made.add_defaults();
        return made;
    }();
    return collection;
}

// The end of a window's bar: four controls, an icon and a word each, More, and the window's own button.
struct Bar {
    Signal<bool>               opened = signal(false);
    std::map<std::string, int> pressed;
    Headless                   headless{[] {
        HeadlessOptions made;
        made.size = {900, 200};
        made.fonts = &fonts();
        return made;
    }()};

    static constexpr std::array<std::string_view, 4> names{"frames", "plugins", "changes", "people"};

    Bar() {
        std::vector<Element> items;
        for (std::size_t index = 0; index < names.size(); ++index) {
            const std::string name(names[index]);
            items.push_back(row({.id = name,
                                 .padding = Edges(0, 7),
                                 .gap = 6,
                                 .align = "center",
                                 .shrink = 0.0f,
                                 .overflow = "fold",
                                 .priority = name == "people" ? 0 : static_cast<int>(10 + index),
                                 .label = "The " + name,
                                 .on = {{"press", [this, name](const Value&) {
                                             ++pressed[name];
                                             if (name == "frames") opened.set(!opened.peek());
                                         }}}},
                                {box({.id = "icon", .width = 16.0f, .height = 16.0f, .shrink = 0.0f}),
                                 row({.id = "word", .shrink = 0.0f, .priority = static_cast<int>(1 + index)}, {text({.text = "word of " + name, .wrap = false})})}));
            if (name == "frames") items.push_back(popover({.id = "card", .label = "How it runs", .open = opened}, {box({.width = 120.0f, .height = 60.0f})}));
        }
        items.push_back(more({.id = "more"}));
        items.push_back(box({.id = "close", .width = 40.0f, .height = 28.0f, .shrink = 0.0f}));
        headless.runtime().mount("main", row({.id = "bar", .height = 40.0f, .gap = 2, .align = "center", .overflow = "fold"}, std::move(items)));
        headless.step();
    }

    [[nodiscard]] Runtime& runtime() { return headless.runtime(); }
    [[nodiscard]] NodeId at(std::string_view path) { return runtime().find(std::string("main/") + std::string(path)); }
    [[nodiscard]] bool in(std::string_view path) {
        const auto node = headless.tree().node(std::string("main/") + std::string(path));
        return node && !node->states.has(State::hidden);
    }
    std::int64_t act(std::string_view path) {
        Invocation call;
        call.actor = {"agent", "test", {}};
        const auto answer = headless.tree().act(std::string("main/") + std::string(path), "activate", call);
        headless.step();
        return answer.exit_code().value_or(-1);
    }
    void wide(float width) {
        runtime().resize({width, 200}, 1);
        headless.step();
    }
};

static UTest cases{"folding", [] {
    "a window made narrower, a point at a time: in each frame every item is whole, and More is there as soon as one is not"_test = [] {
        Bar bar;
        expect(bar.in("frames") && bar.in("people") && !bar.in("more"));
        std::set<std::string> seen;
        for (float width = 900; width >= 130; width -= 1) {
            bar.wide(width);
            std::string shown;
            float end = 0;
            for (const std::string_view name : {"frames", "plugins", "changes", "people", "more", "close"}) {
                const NodeId node = bar.at(name);
                expect(fatal(static_cast<bool>(node))) << name;
                if (bar.runtime().folded(node)) continue;
                const Rect at = bar.runtime().bounds(node);
                expect(at.x >= end - 0.01f && at.right() <= width + 0.02f) << std::format("{} at {} wide: {}..{}", name, width, at.x, at.right());
                end = at.right();
                shown += std::string(name) + (name != "more" && name != "close" && bar.runtime().folded(bar.at(std::string(name) + "/word")) ? "- " : " ");
            }
            seen.insert(shown);
            const bool whole = shown == "frames plugins changes people close ";
            expect(eq(bar.in("more"), !whole)) << shown;
            expect(bar.in("people") && bar.in("close")) << "what always stays";
        }
        expect(eq(seen.size(), std::size_t{8})) << "four words and three controls, one at a time";
    };

    "More lists what is left out by its name; a choice is a press on the thing itself, and closes the list"_test = [] {
        Bar bar;
        bar.wide(170);
        expect(!bar.in("frames") && bar.in("more"));
        bar.headless.step();
        expect(eq(bar.act("more"), 0));
        const auto list = bar.headless.tree().node("main/more/list");
        expect(fatal(list.has_value()));
        expect(list->states.has(State::expanded));
        const auto item = bar.headless.tree().node("main/more/list/frames");
        expect(fatal(item.has_value()));
        expect(eq(item->name, std::string("The frames")));
        expect(eq(bar.act("more/list/frames"), 0));
        expect(eq(bar.pressed["frames"], 1));
        expect(!bar.headless.tree().node("main/more/list")->states.has(State::expanded));
        const auto said = bar.headless.tree().node("main/more");
        expect(said && said->description.contains("The frames")) << "what is behind it is said";
    };

    "what a left-out thing opens stands at More; in again, at itself"_test = [] {
        Bar bar;
        bar.wide(170);
        bar.opened.set(true);
        bar.headless.step();
        bar.headless.step();
        const Rect more = bar.runtime().bounds(bar.at("more"));
        const Rect card = bar.runtime().bounds(bar.at("card"));
        // (One its anchor would put past the window's side stands a little in from it.)
        const float at = more.x + card.width > 170 ? 170 - card.width - std::min(6.0f, std::max(0.0f, 170 - card.width)) : more.x;
        expect(card.y >= more.bottom() && std::abs(card.x - at) < 1.5f)
            << std::format("card {} {}, more {} {}", card.x, card.y, more.x, more.bottom());
        bar.wide(900);
        bar.headless.step();
        const Rect frames = bar.runtime().bounds(bar.at("frames"));
        expect(std::abs(bar.runtime().bounds(bar.at("card")).x - frames.x) < 1.5f);
        expect(!bar.in("more"));
    };

    "the list open, and the window wide again: it closes with More"_test = [] {
        Bar bar;
        bar.wide(170);
        bar.headless.step();
        expect(eq(bar.act("more"), 0));
        bar.wide(900);
        bar.headless.step();
        expect(!bar.in("more"));
        expect(!bar.headless.tree().node("main/more/list")->states.has(State::expanded));
    };
}};

}  // namespace
