// omui.ui.palette:keymap — key bindings as data: keymap@1.
//
// A keymap is a declared data kind (`*.keymap.xdef.json`, `"$format": "keymap@1"`; omui.ui.base owns it, D-209): a
// list of bindings, each a chord (`Mod+Shift+P`, as contracts write theirs), the command it runs (a palette command's
// id: an operation of a catalog) and the scope it holds in (`when`: a name the application says is active, a panel
// or a mode; empty: everywhere). Two bindings of one chord in one scope are a conflict, and the keymap says so — it
// does not choose for them: `conflicts()` lists each with the commands that claim it and where in the file they are.
//
//     { "$format": "keymap@1", "keymap": { "name": "workbench", "bindings": [
//         { "keys": "Mod+Shift+P", "command": "palette.show" },
//         { "keys": "Mod+Z", "command": "undo", "when": "editor", "doc": "Takes the last edit back." } ] } }
export module omui.ui.palette:keymap;

import std;
import omui.core;

export namespace omui::palette {

struct Binding {
    std::string keys;     // as written: "Mod+Shift+P"
    std::string command;  // a command's id
    std::string when;     // the scope it holds in; empty: everywhere
    std::string doc;
    Chord       chord;    // `keys`, `Mod` resolved for the platform the interface follows
    std::string at;       // where it is in the file, a JSON pointer ("/keymap/bindings/3"); empty for one added in code
};

// Several bindings of one chord in one scope.
struct Conflict {
    std::string              keys;  // the chord as the first binding wrote it
    std::string              when;
    std::vector<std::string> commands, at;  // of each binding, in the file's order
};

class Keymap {
public:
    // The bindings of a snapshot, or what is wrong with it, each problem with its place in the text. A chord that does
    // not read, a binding without a command, a key the format has not, a format that is not keymap@1 are problems;
    // conflicts are not: a keymap with one is read, and says so (`conflicts`).
    [[nodiscard]] static std::expected<Keymap, std::vector<std::string>> read(std::string_view json, std::string_view file = "keymap");
    // The snapshot: canonical, so what `read` read is written back to the same text.
    [[nodiscard]] std::string write() const;

    void set_name(std::string name) { name_ = std::move(name); }
    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    // Adds a binding; its chord is read from `keys` (false, and nothing added, when it does not read).
    bool add(std::string keys, std::string command, std::string when = {}, std::string doc = {});
    [[nodiscard]] std::span<const Binding> bindings() const noexcept { return bindings_; }

    [[nodiscard]] std::vector<Conflict> conflicts() const;
    // The command a key press runs where `scopes` are active: a binding of an active scope before a binding for
    // everywhere; of two in one scope the first. None when no binding holds.
    [[nodiscard]] const Binding* find(Key key, Modifiers modifiers, std::span<const std::string> scopes = {}) const noexcept;
    // The chords that run a command, as written, in the file's order.
    [[nodiscard]] std::vector<std::string> keys_of(std::string_view command) const;
    // This keymap with `overlay`'s bindings over it: a binding of the overlay's replaces the one here of the same chord
    // and scope, the others stay; the overlay's others are added. How a person's own keys sit over a default.
    [[nodiscard]] Keymap overlaid(const Keymap& overlay) const;

private:
    std::string          name_;
    std::vector<Binding> bindings_;
};

// A keymap by name, made empty on first use: what a palette's `keymap` names.
[[nodiscard]] Keymap& keymap(std::string_view name);

}  // namespace omui::palette
