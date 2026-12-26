// meng.dynamics.design:behavior — a behaviour (`system@1`, the world plan §5.4; D-389): what an entity does each step
// when no participant sits in its seat, written in TypeScript as a system over the entities that name it:
//
//     export default defineSystem({
//       name: "patrol", reads: ["at_x", "near_x"], writes: ["move_x"],
//       each(e) { e.move_x = e.at_x > 4 ? -1 : e.at_x < -4 ? 1 : e.move_x; },
//     });
//
// `each` is kept as its source text (mlibs.ts: a function is data as its text) and read here as a restricted subset:
// assignments to the entity's outputs (`=`, `+=`, `-=`, `*=`), each an expression of its fields — mlibs.expr's tree,
// compiled once into a typed Program run over every entity of the system in one batch. What the subset cannot say
// (a loop, a call that is not min, max, clamp, abs, floor, ceil, round, sqrt; a read of a field written before it) is
// refused with where. The record it runs over is the `Brain`: where the entity is, how it moves, the nearest other
// entity, the time; and what it does: `move_x`, `move_z` (axes −1 … 1) and `jump`, as a seat's actions drive it.
export module meng.dynamics.design:behavior;

import std;
import mlibs.json;
import mlibs.expr;

export namespace meng::dynamics::design {

// One entity as a behaviour reads and writes it.
struct Brain {
    double time = 0;                                     // seconds since play began
    double at_x = 0, at_y = 0, at_z = 0;                 // where it is
    double velocity_x = 0, velocity_y = 0, velocity_z = 0;
    double near_x = 0, near_y = 0, near_z = 0;           // the nearest other entity, from it (read only when asked)
    double near_distance = 1e9;                          // how far (1e9: none)
    double move_x = 0, move_z = 0;                       // what it does: its axes, −1 … 1
    std::uint8_t jump = 0;                               // and button 0
    std::array<std::uint8_t, 7> reserved{};
};
// The Brain's fields as a program reads them, by name; and the ones a behaviour may write.
[[nodiscard]] std::span<const mlibs::expr::Field> brain_fields();
inline constexpr std::array<std::string_view, 3> brain_outputs{"move_x", "move_z", "jump"};

struct Behavior {
    std::string name;
    std::vector<std::string> reads, writes;     // as declared
    std::string each;                           // its source text
    mlibs::expr::Program program;               // compiled over the Brain
    bool reads_near = false;                    // whether it reads the nearest entity (worked out only then)
};

// A behaviour from a `system@1` value (`{name, reads, writes, each}`). Error: each problem, said with where.
[[nodiscard]] std::expected<Behavior, std::vector<std::string>> read_behavior(const mlibs::json::Node& value);

}  // namespace meng::dynamics::design
