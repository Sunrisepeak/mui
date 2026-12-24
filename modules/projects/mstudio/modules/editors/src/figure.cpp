// mstudio.editors: Mui (editors.cppm's `mui`), the mark of Meng Studio at the start of its window's bar — the brand's
// figure (site/brand/mascot.sprite.xdef.json), her head of sixteen pixels by sixteen, each a vector square. She looks to
// where the person's pointer is, by a pixel, and past the window's edge to where it left; under it she is glad; when
// nobody has done anything for a minute she sleeps. She is drawn again when that changes, never because the pointer
// moved; how one look becomes the next is the parts' motion, as any component's.
module mstudio.editors;

import std;
import mrender.vector;
import omui.core;
import omui.ui.base;
import omui.view;

namespace mstudio::editors {

namespace {

using omui::Point;
using omui::Rect;
using omui::Size;

constexpr int    cells = 16;
constexpr double awake_for = 60;  // seconds after the last thing anyone did

// Her head without her eyes, awake and asleep: '.' nothing, o outline, b body, l body in light, k blush.
using Face = std::array<std::string_view, cells>;
constexpr Face awake{"................", "...o........o...", "..oko......oko..", "..obko....okbo..", ".obbbooooooobbbo", ".obbbbbbbbbbbbbo", "obblbbbbbbbbblbo", "obbbbbbbbbbbbbbo",
                     "obbbbbbbbbbbbbbo", "obkbbbobbobbbkbo", "obbbbbboobbbbbbo", ".obbbbbbbbbbbbo.", ".obbbbbbbbbbbbo.", "..oobbbbbbbboo..", "....oooooooo....", "................"};
constexpr Face asleep{"................", "................", "................", "................", "................", "...o.........o..", "..oko.......oko.", ".obbbooooooobbbo",
                      "obbbbbbbbbbbbbbo", "obbbbbbbbbbbbbbo", "obkbbbobbobbbkbo", "obbbbbboobbbbbbo", ".obbbbbbbbbbbbbo", "..oobbbbbbbbbbo.", "....oooooooooo..", "................"};
// Her colours over a light window and over a dark one, as the brand's palettes have them.
struct Colours {
    std::string_view outline, body, light, blush;
};
constexpr Colours by_day{"#1e1b4b", "#4f46e5", "#818cf8", "#f9a8d4"}, by_night{"#05060a", "#8b85ff", "#b4b0ff", "#f9a8d4"};

// The cells of a face `drawn` says, as one path in a square of sixteen: a run of them in a row one box.
mrender::Path path_of(const Face& face, std::string_view drawn) {
    mrender::Path out;
    for (int row = 0; row < cells; ++row)
        for (int column = 0; column < cells; ++column) {
            int end = column;
            while (end < cells && drawn.contains(face[static_cast<std::size_t>(row)][static_cast<std::size_t>(end)])) ++end;
            if (end == column) continue;
            const float left = static_cast<float>(column), right = static_cast<float>(end), top = static_cast<float>(row);
            out.move_to({left, top}).line_to({right, top}).line_to({right, top + 1}).line_to({left, top + 1}).close();
            column = end;
        }
    return out;
}

// A face's layers from the back: all of it in the outline's colour, then the body, so that no seam shows between two.
struct Layers {
    mrender::Path whole, body, light, blush;
    explicit Layers(const Face& face) : whole(path_of(face, "oblk")), body(path_of(face, "blk")), light(path_of(face, "l")), blush(path_of(face, "k")) {}
};

struct Mui {
    static constexpr std::string_view name = "mui";

    enum class Mood : std::uint8_t { awake, glad, asleep };

    omui::Services* services = nullptr;
    omui::NodeId    node;
    bool            busy = false;            // someone is at work here
    Mood            mood = Mood::awake;
    int             across = 0, down = 0;    // the way she looks: a pixel left or right, up or down
    double          stirred = 0;             // when anyone last did something, on the window's clock
    std::uint64_t   waiting = 0;             // the timer that puts her to sleep

    ~Mui() {
        if (services && waiting) services->cancel(waiting);
    }
    void mount(omui::Services& given, omui::NodeId id) {
        services = &given, node = id;
        given.watch_pointer(id);
        stir();
    }
    bool set_prop(std::string_view property, const omui::Value& value) {
        if (property != "busy") return false;
        busy = value.as_bool();
        if (services) stir();
        return true;
    }
    [[nodiscard]] omui::Value get_prop(std::string_view property) const { return property == "busy" ? omui::Value(busy) : omui::Value{}; }

    void pointer_moved() {
        const std::optional<Point> pointer = services->pointer();
        const Rect box = services->bounds(node);
        if (pointer && !box.empty()) {
            const float x = pointer->x - (box.x + box.width / 2), y = pointer->y - (box.y + box.height / 2), far = std::hypot(x, y);
            // One of eight ways, or straight on where it is upon her: a way takes an eighth of the round.
            constexpr float slant = 0.38268f;
            const auto way = [&](float along) { return far < box.width / 2 || std::abs(along) < slant * far ? 0 : along > 0 ? 1 : -1; };
            show(box.contains(*pointer) ? Mood::glad : Mood::awake, way(x), way(y));
        }
        stir();
    }

    Size measure(omui::MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
        const float side = width.value_or(height.value_or(2.0f * cells));
        return {side, height.value_or(side)};
    }
    void paint(omui::PaintContext& ctx) const {
        static const Layers up(awake), lying(asleep);
        const Layers& face = mood == Mood::asleep ? lying : up;
        const Colours& colours = ctx.theme.dark ? by_night : by_day;
        const Rect all{0, 0, ctx.size.width, ctx.size.height};
        const auto ink = [](std::string_view hex) { return mrender::Paint::solid(omui::Color::hex(hex)); };
        const auto put = [&](const mrender::Path& path, std::string_view hex) { ctx.list.fill_path(path, mrender::FillRule::nonzero, ink(hex)); };
        ctx.list.push_transform(omui::parts::fitted({0, 0, cells, cells}, all));
        ctx.part({.role = "head", .id = "head", .allocation = {0, 0, cells, cells}}, [&] {
            put(face.whole, colours.outline);
            put(face.body, colours.body);
            put(face.light, colours.light);
            put(face.blush, colours.blush);
        });
        const auto cell = [&](float x, float y, float width, float height, std::string_view hex) { ctx.list.fill_rect({x, y, width, height}, ink(hex)); };
        for (const auto& [side, at] : {std::pair{std::string_view("left"), 3.0f}, std::pair{std::string_view("right"), 11.0f}}) {
            const float x = at + (mood == Mood::awake ? static_cast<float>(across) : 0), y = 7 + (mood == Mood::awake ? static_cast<float>(down) : 0);
            ctx.part({.role = "eye", .id = side, .allocation = {x, y, 2, 2}}, [&] {
                switch (mood) {
                    case Mood::awake:
                        cell(x, y, 2, 2, colours.outline);
                        cell(x + 1, y, 1, 1, "#ffffff");
                        break;
                    case Mood::glad:  // an arch
                        cell(x + 1, y, 1, 1, colours.outline);
                        cell(x, y + 1, 1, 1, colours.outline);
                        cell(x + 2, y + 1, 1, 1, colours.outline);
                        break;
                    case Mood::asleep: cell(side == "left" ? 3.0f : 10.0f, 9, 2, 1, colours.outline); break;
                }
            });
        }
        ctx.list.pop_transform();
    }

private:
    void show(Mood next, int next_across, int next_down) {
        if (next == mood && next_across == across && next_down == down) return;
        mood = next, across = next_across, down = next_down;
        services->invalidate_paint(node);
    }
    // Somebody did something: awake from now on, for a minute. One timer, however often: it finds out as it ends.
    void stir() {
        stirred = services->now().count();
        if (mood == Mood::asleep) show(Mood::awake, across, down);
        if (!waiting) rest_in(awake_for);
    }
    void rest_in(double seconds) {
        waiting = services->ambient_after(omui::seconds(seconds), [this] {
            waiting = 0;
            const double still = services->now().count() - stirred;
            if (busy) return;  // told when it ends
            if (still + 0.05 < awake_for) return rest_in(awake_for - still);
            show(Mood::asleep, 0, 0);
        });
    }
};

}  // namespace

omui::Element mui(std::string id, omui::Prop<bool> busy, float side) {
    omui::Element out;
    out.type = &omui::component_type<Mui>();
    out.id = std::move(id);
    out.prop("busy", std::move(busy));
    out.prop("width", omui::Source(omui::Value(static_cast<double>(side)))).prop("height", omui::Source(omui::Value(static_cast<double>(side))));
    out.prop("shrink", omui::Source(omui::Value(0.0)));
    return out;
}

}  // namespace mstudio::editors
