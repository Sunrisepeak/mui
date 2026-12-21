// omui.ui.canvas.kit:chart — a behaviour file as read (not exported):
// its JSON as a plain tree with positions (tree.cpp), and what it compiles to:
// an mlibs.statechart chart and the operations its effects run (CV1.4).
module omui.ui.canvas.kit:chart;

import std;
import omui.core;
import omui.expr;
import mrender.vector;
import omui.ui.canvas;
import mlibs.statechart;
import :declarative;

namespace omui::kit {

namespace sc = mlibs::statechart;

struct Tree {
    enum class Type : std::uint8_t { table, array, text, integer, real, boolean, other };
    // Written out: GCC 16.1 deletes the implicit one of a type that holds a vector of itself.
    Tree() {}
    Type                     type = Type::table;
    int                      line = 0, column = 0;
    std::vector<std::string> keys;   // a table's, in order; items are its values
    std::vector<Tree>        items;  // a table's values, or an array's
    std::string              text;
    double                   number = 0;
    bool                     boolean = false;

    [[nodiscard]] const Tree* get(std::string_view key) const noexcept {
        for (std::size_t i = 0; i < keys.size(); ++i)
            if (keys[i] == key) return &items[i];
        return nullptr;
    }
};

// tree.cpp: the JSON as a tree, or where it is malformed.
[[nodiscard]] std::expected<Tree, world::BehaviorProblem> parse_tree(std::string_view text, std::string_view file);

enum class Event : std::uint8_t { pointer_down, pointer_move, pointer_up, pointer_cancel, tap, key };
inline constexpr std::array<std::string_view, 6> event_names{"pointer_down", "pointer_move", "pointer_up", "pointer_cancel", "tap", "key"};

enum class Op : std::uint8_t {
    capture, move, move_to, resize, raise, select, add_to_selection, toggle_selection, clear_selection,
    connect, disconnect, remove, commit, set, fit, preset, zoom_to,
};

// An operation, its arguments compiled: one of the canvas's (`op`), or its native part's by place (`native`).
struct Step {
    Op                      op = Op::capture;
    std::optional<std::uint16_t> native;
    std::vector<mlibs::expr::Expr> args;
    // An argument that is one of the event record's numbers or truths (`travel.world.x`, `mods.shift`), by its field:
    // read as the record is, no value built.
    std::vector<std::optional<std::uint16_t>> quick;
    std::string             text;  // as written, for the log
    int                     line = 0;
};

// A field of an event's record that a behaviour's conditions read (D-399): each is an input of the behaviour's
// chart, written as the event is applied. A text field is a choice among the names it is compared with (`''`: empty,
// as a null hit's are); `hit` and `over` alone are whether there is one.
enum class Field : std::uint8_t {
    hit, hit_title, hit_kind, hit_node, hit_chosen, hit_bar, over, over_title, over_kind, over_node,
    pointer_x, pointer_y, pointer_world_x, pointer_world_y, pointer_button, pointer_clicks,
    press_x, press_y, press_world_x, press_world_y, press_button, press_clicks,
    delta_x, delta_y, delta_world_x, delta_world_y, travel_x, travel_y, travel_world_x, travel_world_y,
    mods_shift, mods_ctrl, mods_alt, mods_meta, mods_mod, key, selection_count, zoom, args,
};
struct FieldInfo {
    std::string_view name;
    sc::InputKind    kind = sc::InputKind::number;  // boolean, number, or choice (a text)
};
inline constexpr std::array<FieldInfo, 39> fields{{
    {"hit", sc::InputKind::boolean}, {"hit.title", sc::InputKind::boolean}, {"hit.kind", sc::InputKind::choice}, {"hit.node", sc::InputKind::choice},
    {"hit.chosen", sc::InputKind::boolean}, {"hit.bar", sc::InputKind::boolean},
    {"over", sc::InputKind::boolean}, {"over.title", sc::InputKind::boolean}, {"over.kind", sc::InputKind::choice}, {"over.node", sc::InputKind::choice},
    {"pointer.x"}, {"pointer.y"}, {"pointer.world.x"}, {"pointer.world.y"}, {"pointer.button", sc::InputKind::choice}, {"pointer.clicks"},
    {"press.x"}, {"press.y"}, {"press.world.x"}, {"press.world.y"}, {"press.button", sc::InputKind::choice}, {"press.clicks"},
    {"delta.x"}, {"delta.y"}, {"delta.world.x"}, {"delta.world.y"}, {"travel.x"}, {"travel.y"}, {"travel.world.x"}, {"travel.world.y"},
    {"mods.shift", sc::InputKind::boolean}, {"mods.ctrl", sc::InputKind::boolean}, {"mods.alt", sc::InputKind::boolean}, {"mods.meta", sc::InputKind::boolean},
    {"mods.mod", sc::InputKind::boolean}, {"key", sc::InputKind::choice}, {"selection.count"}, {"zoom"}, {"vars.args", sc::InputKind::choice},
}};

// A field the chart reads — of the event's record (`fields`), or the behaviour's native part's past them — and its
// input.
struct Read {
    std::uint16_t field = 0;
    sc::InputId   input{};
};

// A built-in's native part (D-401): what is not a gesture — the computations its file's operations call (snapping,
// hit geometry), the fields its conditions read beyond the event's record, its drawing (reading the behaviour's
// state), and the actions it adds to nodes. The file is the gesture; this is the rest.
struct NativeOperation {
    world::BehaviorOperation info;
    std::size_t              least = 0, most = 0;  // arguments
};
// What a native part's drawing reads of its behaviour: whether a state is active.
struct Gesture {
    const sc::Chart& chart;
    const sc::Run&   run;
    [[nodiscard]] bool in(std::string_view state) const {
        const auto id = chart.state(state);
        return id && run.active(*id);
    }
};
class Native {
public:
    virtual ~Native() = default;
    // An operation of its kind's table by its place, its arguments evaluated; what went wrong, if something did.
    virtual std::optional<std::string> run(world::Host& h, std::size_t operation, std::span<const Value> args) = 0;
    // A field of its kind's table by its place, as an event is applied (`in`: the pointer's, none for a key).
    [[nodiscard]] virtual double field(world::Host& h, std::size_t field, const world::PointerInput* in) const {
        (void)h, (void)field, (void)in;
        return 0;
    }
    virtual void paint_under(world::Host&, mrender::DisplayList&, const Gesture&) {}
    virtual void paint_over(world::Host&, mrender::DisplayList&, const Gesture&) {}
    virtual void describe(world::Host&, world::NodeRef, spec::SemanticNode&) {}
    [[nodiscard]] virtual std::optional<ActResult> act(world::Host&, world::NodeRef, std::string_view, const Value&) { return std::nullopt; }
    virtual void unmounted(world::Host&) {}
};
struct NativeKind {
    std::span<const NativeOperation>                               operations;
    std::span<const FieldInfo>                                     fields;
    std::function<std::unique_ptr<Native>(std::string_view args)> make;
};

struct ActionDef {
    std::string                                       name, doc, answer;
    spec::Effect                                      effect = spec::Effect::reversible;
    std::vector<std::pair<std::string, std::string>> args;
    std::optional<mlibs::expr::Expr>                         when;
    std::vector<Step>                                 steps;
};

// A behaviour compiled (CV1.4): its statechart (mlibs.statechart), and its action table — what each state's entry
// and exit and each transition do, by index, run in the order the run's effects give.
struct Chart {
    std::string                                       name, file, doc;
    int                                               priority = 0;
    sc::Chart                                         chart;
    std::array<sc::EventId, 6>                        events{};   // by Event
    std::vector<std::vector<Step>>                    entry, exit;  // by state (the root's: none)
    std::vector<std::vector<Step>>                    steps;        // by transition
    std::vector<Read>                                 reads;        // the record's fields the conditions read
    std::vector<std::pair<std::string, sc::InputId>>  vars;         // declared variables (`vars.<name>`), by name
    std::vector<ActionDef>                            actions;
    std::span<const FieldInfo>                        native_fields;  // a built-in's native part's (its kind's, static)
};

// A behaviour file compiled (with a built-in's native part, or none); each problem at its line.
[[nodiscard]] std::expected<std::vector<Chart>, world::BehaviorProblems> compile_behaviors(std::string_view text, std::string_view file, const NativeKind* native);
// A built-in: its shipped behaviour file compiled with its native part and registered under its name (the kind
// outlives the registration: a static of the kit's).
void register_builtin(std::string_view text, std::string_view file, const NativeKind& native);

// The built-ins' native parts (select.cpp, move.cpp, connect.cpp, overlays.cpp).
const NativeKind& select_native();
const NativeKind& drag_native();
const NativeKind& resize_native();
const NativeKind& connect_native();
const NativeKind& minimap_native();

}  // namespace omui::kit
