// Kiln on screen: a state of the game as a display list.
//
//   auto picture = kiln::Picture::make(images, kiln::level::first());
//   picture->show(state);                     // each frame: reads the state
//   picture->draw(list, {0, 0, 768, 384});
//
// The world is shown by meng.cellular.present's ladders (D-178): what the level calls scenery is simulated
// beside the world where there is room and drawn as placed where there is not; the light is a glow, or below
// that frames of a flame baked once from the glow's own form of a hearth, or the shade alone. The game's state
// is read, never written: the same game at every step. Over the world: what flies, the wand's bolts, the exit,
// and Mui — a pixel cat, each pixel a rectangle.
export module omui.showcase.kiln.picture;
import std;
export import omui.showcase.kiln.sim;
export import meng.cellular.present.world;

export namespace kiln {
namespace ca = meng::cellular;

// What a frame between two steps blends from: Mui's place and each bolt's as of a step. A window drawing at the display's
// rate (120 a second) between the simulation's 60 steps keeps the poses before the step it last took (`keep(state,
// poses)` before `step`) and gives the frame's `alpha` toward the state's own: the frame shows the time one step behind
// the clock, so every frame is between two states the game has computed. The matter itself (the cells) is the state's:
// it changes at the steps.
struct Poses {
    float                             x = 0, y = 0;  // Mui's, in cells
    std::vector<std::pair<float, float>> bolts;
};
// `state`'s poses, put in `into` (its room kept).
void keep(const State& state, Poses& into);
struct Between {
    const Poses* before = nullptr;  // none: the state's own
    float        alpha = 1;         // 0: the poses before, 1: the state's own
};

class Picture {
public:
    // `best_light`, `scenery_alive`: what this device shows at most.
    [[nodiscard]] static std::expected<Picture, std::string> make(mrender::ImageStore& store, const Level& level, ca::Light best_light = ca::Light::glow, bool scenery_alive = true);

    // The world's part, with its ladders (`ca::WorldPicture::ladders()` for a governor), set and describe().
    [[nodiscard]] ca::WorldPicture& world() noexcept { return *world_; }
    [[nodiscard]] const ca::WorldPicture& world() const noexcept { return *world_; }
    // `between`: a frame between two steps (Mui and the bolts blended, the cells the state's).
    void show(const State& state, Between between = {});
    // The whole cavern into `dest` (a cell is dest.width / the cavern's width across).
    void draw(mrender::DisplayList& list, mlibs::geom::Rect dest) const;

private:
    Picture() = default;
    std::optional<ca::WorldPicture> world_;
    ca::Shape shape_;
    Cat cat_;
    std::vector<Bolt> bolts_;
    ca::Tile exit_;
    std::uint64_t frame_ = 0;
    std::uint64_t world_frame_ = ~std::uint64_t{0};  // the step the world's cells were last shown at
    Outcome outcome_ = Outcome::playing;
};

}  // namespace kiln
