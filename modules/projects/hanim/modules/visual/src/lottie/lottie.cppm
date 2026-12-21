// hanim.lottie — a Lottie animation as hanim's (D-359; the plan 2026-12-21's HX1): mlibs.lottie's model mapped once
// to hanim's values — every animated property a track of keys on hanim's eases (Lottie's handles are cubic-bézier
// eases; a hold is a hold), a position's spatial tangents a path its keys travel along by arc length, every path,
// trim and repeat hanim.core's own (`trim_contours`, `repeat`) — and the scene drawn at any time into mrender's
// display list: layers with their parents, in and out points, start times and stretches, precompositions (time
// remapped too), masks and track mattes (MR5's), shapes with their groups' transforms, fills and strokes (dashes
// too), linear and centred radial gradients. Drawing is a pure function of the time: any frame, in any order, the
// same list. What it cannot draw is not dropped in silence: each item is a refusal at its JSON pointer with what to
// write instead, left out or drawn without what it names.
//
//     auto model = mlibs::lottie::read(text, "loader.json");
//     auto scene = hanim::lottie::import(*model);
//     for (const auto& refusal : scene.refused) log(refusal.text());   // /layers/2/ef/0: an effect … (drawn without it)
//     scene.draw(hanim::seconds(0.5), list);                            // the frame at half a second
export module hanim.lottie;

import std;
export import hanim.core;
export import mlibs.lottie;
export import mrender.vector;
export import mlibs.geom;

export namespace hanim::lottie {

// What the mapping did not take: where it is (its JSON pointer), what it is and what to write instead; `left_out`:
// whether it is not drawn at all, or what holds it is drawn without it.
struct Refusal {
    std::string at;
    std::string what;
    std::string instead;
    bool        left_out = true;
    [[nodiscard]] std::string text() const;  // at: what, left out (instead)
};

namespace detail {
struct SceneData;
}

// A text layer's glyphs as the caller sets them (its fonts, its shaping): a document's text in its font and size,
// justified as it says, each glyph's outline in the layer's units with the first line's baseline at y 0, in reading
// order. hanim.studio sets text with mlibs.text.
using SetText = std::function<std::expected<std::vector<mlibs::geom::PathData>, std::string>(const mlibs::lottie::Animation& animation,
                                                                                             const mlibs::lottie::TextDocument& document)>;

struct Options {
    SetText set_text;  // none: a text layer is refused, and says how to give it
};

// The animation as hanim draws it: its size, its time and the scene behind them.
class Scene {
public:
    int    width = 0, height = 0;   // the composition's, what it is drawn in
    double frame_rate = 60;
    double in_point = 0, out_point = 0;  // frames
    std::vector<Refusal> refused;

    // How long it plays: (out − in) frames at its rate.
    [[nodiscard]] seconds duration() const noexcept { return seconds{(out_point - in_point) / frame_rate}; }
    // The composition at `time` from its start (frame in_point + time × rate), recorded into `list` in the
    // composition's units. Before the start or after the end: the frame there, as the layers' times say.
    void draw(seconds time, mrender::DisplayList& list) const;
    // The same at a frame of the composition.
    void draw_frame(double frame, mrender::DisplayList& list) const;

private:
    friend Scene import(const mlibs::lottie::Animation& animation, const Options& options);
    std::shared_ptr<const detail::SceneData> data_;
};

// The animation mapped: what it draws, and every refusal.
[[nodiscard]] Scene import(const mlibs::lottie::Animation& animation, const Options& options = {});

}  // namespace hanim::lottie
