// omui.ui.canvas.kit:chart — a behaviour file as read (not exported):
// its JSON as a plain tree with positions (tree.cpp), and what it compiles to:
// an mlibs.statechart chart and the operations its effects run (CV1.4).
module omui.ui.canvas.kit:chart;

import std;
import omui.core;
import omui.expr;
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

// An operation, its arguments compiled.
struct Step {
    Op                      op = Op::capture;
    std::vector<mlibs::expr::Expr> args;
    std::string             text;  // as written, for the log
    int                     line = 0;
};

// A field of an event's record that a behaviour's conditions read (D-399): each is an input of the behaviour's
// chart, written as the event is applied. A text field is a choice among the names it is compared with (`''`: empty,
// as a null hit's are); `hit` and `over` alone are whether there is one.
enum class Field : std::uint8_t {
    hit, hit_title, hit_kind, hit_node, over, over_title, over_kind, over_node,
    pointer_x, pointer_y, pointer_world_x, pointer_world_y, pointer_button, pointer_clicks,
    press_x, press_y, press_world_x, press_world_y, press_button, press_clicks,
    delta_x, delta_y, delta_world_x, delta_world_y, travel_x, travel_y, travel_world_x, travel_world_y,
    mods_shift, mods_ctrl, mods_alt, mods_meta, mods_mod, key, selection_count, zoom,
};
struct FieldInfo {
    std::string_view name;
    sc::InputKind    kind = sc::InputKind::number;  // boolean, number, or choice (a text)
};
inline constexpr std::array<FieldInfo, 36> fields{{
    {"hit", sc::InputKind::boolean}, {"hit.title", sc::InputKind::boolean}, {"hit.kind", sc::InputKind::choice}, {"hit.node", sc::InputKind::choice},
    {"over", sc::InputKind::boolean}, {"over.title", sc::InputKind::boolean}, {"over.kind", sc::InputKind::choice}, {"over.node", sc::InputKind::choice},
    {"pointer.x"}, {"pointer.y"}, {"pointer.world.x"}, {"pointer.world.y"}, {"pointer.button", sc::InputKind::choice}, {"pointer.clicks"},
    {"press.x"}, {"press.y"}, {"press.world.x"}, {"press.world.y"}, {"press.button", sc::InputKind::choice}, {"press.clicks"},
    {"delta.x"}, {"delta.y"}, {"delta.world.x"}, {"delta.world.y"}, {"travel.x"}, {"travel.y"}, {"travel.world.x"}, {"travel.world.y"},
    {"mods.shift", sc::InputKind::boolean}, {"mods.ctrl", sc::InputKind::boolean}, {"mods.alt", sc::InputKind::boolean}, {"mods.meta", sc::InputKind::boolean},
    {"mods.mod", sc::InputKind::boolean}, {"key", sc::InputKind::choice}, {"selection.count"}, {"zoom"},
}};

// A field the chart reads, and its input.
struct Read {
    Field       field = Field::hit;
    sc::InputId input{};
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
};

}  // namespace omui::kit
