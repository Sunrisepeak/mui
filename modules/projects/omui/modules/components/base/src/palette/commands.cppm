// omui.ui.palette:commands — the operations of any catalog as commands, and the sets they are offered in.
//
// A catalog (`std::span<const meng::agent::control::CatalogEntry>`: a product's `<product>.ops.xdef.ts`, generated
// into its code) says each operation's name, summary, parameters, effect and keywords. A `CommandSet` holds the
// commands of the catalogs added to it, each with the runner that performs its operations — an agent session, a
// subject, the application's own function — and finds them by words. Nothing here draws or reads keys.
export module omui.ui.palette:commands;

import std;
import omui.core;
import meng.agent.control;

export namespace omui::palette {

struct Param {
    std::string name, type, doc;  // type: bool integer number seconds string json, or a named kind
    std::vector<std::string> values;  // a closed set of words; empty: any
    bool optional = false;
};

struct Command {
    std::string       id;         // what runs it: the operation's name, or `<source>.<operation>` where two sets have one name
    std::string       source;     // the catalog it came from
    std::string       operation;  // the operation's whole name
    std::string       title;      // its summary
    std::string       keywords;   // words an intent may use for it
    std::vector<Param> params;
    Effect            effect = Effect::read;
    bool              person = false;
    // What an operation of this effect asks before it runs: nothing, or "yes" for what cannot be taken back or reaches outside.
    [[nodiscard]] bool asks() const noexcept { return effect == Effect::irreversible || effect == Effect::external; }
    std::string about{};  // what it does, whole, where its name is only the first of it: searched, too
};

struct Call {
    std::string source, operation;
    Value       args;
    std::string answer;  // "yes" for what asks
    Actor       actor;   // who asks: a runner acts as them, never as more than them
};

struct Outcome {
    bool        ok = true;
    std::string text;  // what it says: the result in words, or why it did not run (with the way out the catalog gave)
    Value       data;
};

using Runner = std::function<Outcome(const Call&)>;

class CommandSet {
public:
    // Every operation of a catalog as a command of `source`, run by `runner`. A source added again replaces its commands.
    void add_catalog(std::string source, std::span<const meng::agent::control::CatalogEntry> entries, Runner runner);
    // One command of your own.
    void add(Command command, Runner runner);
    void remove(std::string_view source);

    [[nodiscard]] const std::vector<Command>& commands() const noexcept { return commands_; }
    [[nodiscard]] const Command* find(std::string_view id) const noexcept;
    // The commands every word of `words` is found in (the operation's name, its summary or its keywords), those whose
    // words begin with the first word first, then the person's own, then by id; all of them for none.
    [[nodiscard]] std::vector<const Command*> match(std::string_view words) const;
    // Runs a command with arguments as data: they are checked against its parameters first (a parameter missing, a
    // word outside a closed set, a value of the wrong type), so a runner is only given what fits. A command that asks
    // and is given no "yes" does not run, and says so; a command that is the person's runs for a person alone.
    [[nodiscard]] Outcome run(const Command& command, const Value& args, std::string_view answer, const Actor& by) const;

private:
    struct Entry {
        std::string source;
        Runner      runner;
    };
    std::vector<Command> commands_;
    std::vector<Entry>   runners_;  // by command, the same order
};

// A set by name, made empty on first use (as scenes and models are): what a palette's `set` names.
[[nodiscard]] CommandSet& command_set(std::string_view name);

// A parameter's text read as the type says (what a person types in the field): a Value, or why not.
[[nodiscard]] std::expected<Value, std::string> read_argument(const Param& param, std::string_view text);

}  // namespace omui::palette
