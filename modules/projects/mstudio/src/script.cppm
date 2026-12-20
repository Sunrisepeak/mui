// mstudio:script — a script plugin's context (the design 2026-12-20 §10, §13.4: no ambient authority): a QuickJS
// runtime of its own with the language alone — no files, no network, no processes, no clock, no randomness — bounded
// in memory, stack and time a call. What it may reach is one function, `request`, which the host answers through
// the plugin's session, decided like any other request; and what it gives is the operations it defines.
//
//     // main.ts of a script plugin
//     import { operation, request } from "mstudio/plugin";
//     operation("notes.add", (asked) => {
//       const tree = request({ op: "tree", subject: "document", depth: 1 });
//       return { added: asked.text, nodes: tree.data.nodes.length };
//     });
export module mstudio:script;

import std;

export namespace mstudio {

// What the host gives a script: its answer to a request (a JSON object, as it is sent), as JSON — `{"data": …}` when it
// was done, `{"error": {"code", "text"}}` when not.
using ScriptRequest = std::function<std::string(std::string_view request)>;

struct ScriptLimits {
    std::size_t memory_bytes = 32 * 1024 * 1024;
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

    struct Impl;

private:
    explicit ScriptContext(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

// The module a script imports its API from.
inline constexpr std::string_view plugin_module = "mstudio/plugin";

}  // namespace mstudio
