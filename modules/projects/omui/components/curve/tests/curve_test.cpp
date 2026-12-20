// The curve editor as a person and an agent meet it: curves read into keys and handles that agents can see;
// keys and Bézier controls moved by actions, by the pointer and by the keys; every gesture one entry of the
// history, undone exactly; a screen reader's reading of every key; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.curve;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

Value ease_curve() {
    return Value::List{Value{}.set("id", "ease").set("name", "Ease").set("keys", Value::List{
        Value{}.set("at", 0).set("value", 0).set("ease", "cubic-bezier(0.2, 0, 0, 1)"),
        Value{}.set("at", 1).set("value", 1)})};
}

}  // namespace

UTest cases{"ui.curve", [] {

    "the editor mounts with its curves, and the model reads them"_test = [] {
        HeadlessOptions options;
        options.size = {480, 320};
        options.fonts = &fonts();
        Headless h(options);
        h.mount("main", curve_editor({.id = "ease", .curves = ease_curve()}));
        h.step();
        const auto curves = curve::read(ease_curve());
        expect(curves.has_value() && curves->size() == 1 && (*curves)[0].keys.size() == 2) << "one curve of two keys";
        expect(eq((*curves)[0].keys[0].ease == hanim::ease::standard, true)) << "the easing read as hanim's";
    };
}};
