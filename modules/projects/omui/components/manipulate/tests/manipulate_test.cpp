// The manipulator as a person and an agent meet it: boxes moved, resized, aligned and chosen by actions, by the
// pointer and by the keys; snapping to the boxes about them, a frame, guides and a grid, with the guides it meets;
// align and distribute; every gesture one entry of the history, undone exactly; the same pixels on every platform.
import std;
import mlibs.text.harfbuzz;

import omui.ui.manipulate;
import omui.host.headless;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace omui;
namespace mp = omui::manipulate;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection f = [] {
        mlibs::text::FontCollection c{mlibs::text::harfbuzz::shaper()};
        (void)c.add_defaults();
        return c;
    }();
    return f;
}

Value box(std::string_view id, double x, double y, double width, double height) {
    return Value{}.set("id", std::string(id)).set("x", x).set("y", y).set("width", width).set("height", height);
}

}  // namespace

UTest cases{"ui.manipulate", [] {

    "the editor mounts with its boxes, and the arithmetic reads them"_test = [] {
        HeadlessOptions options;
        options.size = {600, 360};
        options.fonts = &fonts();
        Headless h(options);
        h.mount("main", manipulator({.id = "stage", .items = Value::List{box("a", 10, 10, 100, 50), box("b", 200, 80, 60, 60)}}));
        h.step();
        const mp::Box one{10, 10, 100, 50};
        expect(eq(one.right(), 110.0) && eq(one.centre_y(), 35.0)) << "a box's edges";
        expect(eq(mp::union_of(std::vector<mp::Box>{one, {200, 80, 60, 60}}).width, 250.0)) << "and the union of two";
    };
}};
