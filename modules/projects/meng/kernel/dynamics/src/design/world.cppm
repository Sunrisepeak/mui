// meng.dynamics.design:world — a world document's value (`world@2`, the world plan §6) read and built. A world is its
// label, its settings (steps a second, gravity, how long it runs), its lattice of cells, its entities and its own
// components. Each entity has a stable id: a body (moving, fixed or kinematic, a box, sphere or capsule, a material's
// mechanical numbers) or a character, placed (`at`, `turn`, `scale`) and set going (`velocity`, `spin`), with the
// components its game declares, a seat a participant may take, and a behaviour it runs. Reading is strict: every
// problem is at its pointer, with what to write instead. A world is built before it is written: what does not build
// is never kept.
export module meng.dynamics.design:world;

import std;
import mlibs.json;
import mlibs.delivery;
import meng.dynamics.rigid3;

export namespace meng::dynamics::design {

struct Settings {
    int hz = 60;                                // steps a second
    std::array<double, 3> gravity{0, -9.81, 0};  // m/s²
    double duration = 10;                       // seconds a design looks over
};

enum class Body : std::uint8_t { moving, fixed, kinematic };
[[nodiscard]] std::string_view name_of(Body body) noexcept;

struct ShapeSpec {
    enum class Form : std::uint8_t { box, sphere, capsule } form = Form::box;
    std::array<double, 3> half{0.5, 0.5, 0.5};  // a box's half extents
    double radius = 0.5, half_height = 0.5;     // a sphere's, a capsule's
};

struct MaterialSpec {
    double density = 1000, friction = 0.6, restitution = 0;
};

struct CharacterSpec {
    double height = 1.8, radius = 0.3;
};

struct SeatSpec {
    std::string view = "player", tier = "human";
    std::vector<std::string> who{"*"};
};

struct Entity {
    std::string id, label;
    Body body = Body::moving;
    ShapeSpec shape;
    std::optional<CharacterSpec> character;  // a character in place of a body
    std::array<double, 3> at{0, 0, 0}, scale{1, 1, 1}, velocity{0, 0, 0}, spin{0, 0, 0};
    std::array<double, 4> turn{0, 0, 0, 1};
    MaterialSpec material;
    std::string components = "{}";  // by component, as JSON (their fields are the game's schema's)
    std::optional<SeatSpec> seat;
    std::string behavior;            // the behaviour it runs, by name
    // What it looks like: an asset by what it is (`{kind, hash}`, mlibs.delivery), loaded through a resolver when
    // the world is played — a project's store while it is made, a release's pack after.
    std::optional<mlibs::delivery::AssetRef> look;
};

// A world's lattice (meng.cellular's cells): rows of characters, the first row the top, a character a cell, and what
// each character is — a material of the definition (`stone`) or a role the game gives it (`start`, `body:wood`). A
// character the legend does not name is air. Scenery is matter only shown, never simulated (D-178).
struct SceneryArea {
    std::array<int, 4> at{};  // cells: left, top, width, height
    std::string material;
};
struct CellsSpec {
    std::vector<std::pair<char, std::string>> legend;
    std::vector<std::string> rows;
    std::vector<SceneryArea> scenery;
};

// A source of particles that carry matter (meng.particles; the world plan §5.6): `rate` a second born at `at`, thrown
// along `direction` within `cone` radians at `speed` m/s, each `size` across and living `life` seconds, of `material`
// (a material of meng.matter's table) at `kelvin` (none: its material's own start). Played, they fly, land on the
// world's fixed boxes and take part in matter's laws — a drop near a fire boils. Particles that are only seen are
// hanim's (`hanim::Emitter`), not the world's.
struct EmitterSpec {
    std::string id;
    std::array<double, 3> at{0, 0, 0}, direction{0, 1, 0};
    double cone = 0.3, speed = 2, rate = 30, life = 2, size = 0.02;
    std::string material;  // required: what they are made of
    std::optional<double> kelvin;
};

struct WorldSpec {
    std::string label;
    Settings settings;
    std::optional<CellsSpec> cells;
    std::vector<Entity> entities;
    std::vector<EmitterSpec> emitters;
    std::string components = "{}";  // the world's own, by component, as JSON (a game's numbers for it)
};

// A world's value read (the composed document's `world`). Error: every problem, each `<pointer>: <what>, <way out>`.
[[nodiscard]] std::expected<WorldSpec, std::vector<std::string>> read_world(const mlibs::json::Node& value);

// A world built: its rigid world, and the body or character each entity is, by id.
struct Built {
    rigid3::World world;
    std::vector<std::pair<std::string, rigid3::BodyId>> bodies;
    std::vector<std::pair<std::string, rigid3::CharacterId>> characters;
};
[[nodiscard]] std::expected<Built, std::string> build(const WorldSpec& spec);

// The size an editor draws an entity at (its shape's extents times its scale) and the shape's name.
[[nodiscard]] std::pair<std::string, std::array<double, 3>> extent_of(const Entity& entity);

}  // namespace meng::dynamics::design
