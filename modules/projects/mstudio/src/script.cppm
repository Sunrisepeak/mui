// mstudio:script — a script plugin's context (the design 2026-12-20 §10, §13.4: no ambient authority): a script host
// of its own (mlibs.ts) with the language alone — no files, no network, no processes, no clock, no randomness — bounded
// in memory, stack and time a call. What it may reach is one function, `request`, which the host answers through
// the plugin's session, decided like any other request; and what it gives is the operations it defines, its state
// (kept across a reload, and its sources: what an undo gives back byte for byte) and, a domain's, its design's
// structure and properties (meng.agent.design@1).
//
//     // main.ts of a script plugin
//     import { operation, request, state, design } from "mstudio/plugin";
//     let notes: Array<{ at: string; text: string }> = [];
//     state(() => notes, (kept) => { notes = kept; });
//     operation("notes.add", (asked) => {
//       notes.push({ at: asked.at, text: asked.text });
//       // `undo`: the request that takes it back; `changed`: where, as the book of changes keeps it.
//       return { notes: notes.length, undo: { op: "notes.remove", index: notes.length - 1 }, changed: [{ at: `notes/${notes.length - 1}` }] };
//     });
//     design({ children: (address) => […], properties: (address) => […] });  // what a generic editor reads
export module mstudio:script;

import std;
import mlibs.ts;

export namespace mstudio {

// What the host gives a script: its answer to a request (a JSON object, as it is sent), as JSON — `{"data": …}` when it
// was done, `{"error": {"code", "text"}}` when not.
using ScriptRequest = std::function<std::string(std::string_view request)>;

struct ScriptLimits {
    std::size_t memory_bytes = 32 * 1024 * 1024;
    std::size_t stack_bytes = mlibs::ts::script_stack();
    std::chrono::milliseconds time{500};  // a call's: its module's evaluation, one operation
};

class ScriptContext {
public:
    // The module `entry` (TypeScript or JavaScript) evaluated in a context of its own; it imports `mstudio/plugin`
    // and its own files beside it. Error: what was thrown, with where.
    [[nodiscard]] static std::expected<std::unique_ptr<ScriptContext>, std::string> open(const std::filesystem::path& entry, ScriptRequest request,
                                                                                        ScriptLimits limits = {});
    ~ScriptContext();
    ScriptContext(const ScriptContext&) = delete;
    ScriptContext& operator=(const ScriptContext&) = delete;

    // The operations it defined, by name, in the order defined.
    [[nodiscard]] std::vector<std::string> operations() const;
    // One of them, given the request (a JSON object): what it returned, as JSON. Error: what it threw, or that it ran
    // out of its time or memory.
    [[nodiscard]] std::expected<std::string, std::string> call(std::string_view operation, std::string_view request);
    // The bytes its runtime holds now (QuickJS's own count): what a plugin's usage says of its memory.
    [[nodiscard]] std::size_t memory() const;

    // Whether it gave its state (`state(save, restore)`), and its design (`design({children, properties, kinds})`).
    [[nodiscard]] bool keeps_state() const;
    [[nodiscard]] bool designs() const;
    // Its state as `save` gives it (JSON); `restore` given such a text. Error: it has none, or what it threw.
    [[nodiscard]] std::expected<std::string, std::string> save();
    [[nodiscard]] std::expected<void, std::string> restore(std::string_view json);
    // A facet of its design asked — `kinds`, `children`, `properties` — with its argument (JSON): what it returned, as
    // JSON. Error: it has no design or no such facet, or what it threw.
    [[nodiscard]] std::expected<std::string, std::string> design(std::string_view facet, std::string_view argument);

    struct Impl;

private:
    explicit ScriptContext(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

// The module a script imports its API from.
inline constexpr std::string_view plugin_module = "mstudio/plugin";

}  // namespace mstudio
