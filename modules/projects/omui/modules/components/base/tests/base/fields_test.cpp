// omui.ui.base's typed fields (the design 2026-12-20 §7, its plan's O1): each property type a design service declares
// edited by its widget — a number with its unit, an integer, a boolean, a colour, a choice, a vector a component, a
// duration, JSON — the value going in and out as JSON, a change reported once it is committed; and the fields
// drawn, a picture kept for review.
import std;
import mlibs.text.harfbuzz;
import omui.ui.base;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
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

std::int64_t act(Headless& h, std::string_view id, std::string_view action, Value args = {}) {
    Invocation call;
    call.args = std::move(args);
    call.actor = {"agent", "test", {}};
    const auto answer = h.tree().act(id, action, call);
    h.step();
    return answer.exit_code().value_or(-1);
}

}  // namespace

static UTest cases{"omui.fields", [] {
    "each type its widget; a committed change comes out as JSON"_test = [] {
        HeadlessOptions options;
        options.size = {420, 420};
        options.fonts = &fonts();
        Headless h(options);
        std::vector<std::string> sent;
        const auto keep = [&](std::string_view id) { return [&sent, id = std::string(id)](std::string json) { sent.push_back(id + "=" + json); }; };
        h.mount("main", column({.id = "form", .padding = 8, .gap = 6},
                               {field({.id = "radius", .type = "number", .value = "12", .unit = "px", .minimum = 0, .label = "radius", .on_changed = keep("radius")}),
                                field({.id = "count", .type = "integer", .value = "3", .label = "count", .on_changed = keep("count")}),
                                field({.id = "shown", .type = "boolean", .value = "true", .label = "shown", .on_changed = keep("shown")}),
                                field({.id = "tint", .type = "color", .value = "\"#ffcc33\"", .label = "tint", .on_changed = keep("tint")}),
                                field({.id = "ease", .type = "ease", .value = "\"linear\"", .values = {"linear", "in", "out"}, .label = "ease", .on_changed = keep("ease")}),
                                field({.id = "at", .type = "vector", .value = "[1,2.5]", .label = "at", .on_changed = keep("at")}),
                                field({.id = "length", .type = "duration", .value = "0.5", .label = "length", .on_changed = keep("length")}),
                                field({.id = "data", .type = "json", .value = R"({"a":1,"cut":{"tint":"#102030","word":"h"}})", .label = "data", .on_changed = keep("data")})}));
        h.settle();
        expect(eq(act(h, "main/radius", "set_value", Value{}.set("value", 20.0)), std::int64_t{0}));
        expect(eq(act(h, "main/count", "set_value", Value{}.set("value", 7.4)), std::int64_t{0}));
        expect(eq(act(h, "main/shown", "toggle"), std::int64_t{0}));
        expect(eq(act(h, "main/tint", "set_value", Value{}.set("value", "#3366ff")), std::int64_t{0}));
        expect(eq(act(h, "main/ease", "set_value", Value{}.set("value", "out")), std::int64_t{0}));
        expect(eq(act(h, "main/at/at.y", "set_value", Value{}.set("value", 4.0)), std::int64_t{0}));
        expect(eq(act(h, "main/length", "set_value", Value{}.set("value", 1.25)), std::int64_t{0}));
        expect(eq(act(h, "main/data/row:0/box:1/data.a", "set_value", Value{}.set("value", 2.0)), std::int64_t{0})) << "an object by its members";
        expect(eq(act(h, "main/data/column:0/box:0/data.cut/row:0/box:1/data.cut.tint", "set_value", Value{}.set("value", "#ffffff")), std::int64_t{0})) << "… and theirs";
        h.settle();
        const std::vector<std::string> expected{"radius=20", "count=7", "shown=false", "tint=\"#3366ff\"", "ease=\"out\"", "at=[1,4]", "length=1.25", R"(data={"a":2,"cut":{"tint":"#102030","word":"h"}})", R"(data={"a":1,"cut":{"tint":"#ffffff","word":"h"}})"};
        expect(sent == expected) << std::format("{}", sent);
        expect(h.save_png(scratch_dir("omui-fields") / "fields.png").has_value());
    };

    "a component's name: x y z w, then its index"_test = [] {
        expect(component_name(0, 3) == "x" && component_name(3, 4) == "w" && component_name(4, 5) == "4");
    };
}};
