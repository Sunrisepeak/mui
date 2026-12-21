// hanim.studio:changes — the four changes of a subject whose documents are JSON files in a directory (`machine`, `rig`):
// `<name>.set`, `.insert`, `.remove` and `.move`, where by `file` and a JSON `pointer` or by a designed node's address
// (with a `property` for `set`). Each is spliced into the text (`edit`), the whole document read before it is written
// (what is kept always reads), and answered with what changed by address and the request that takes it back.
//
//     edit::JsonSubject rigs{.name = "rig", .suffix = ".rig.xdef.json", .directory = directory,
//                            .locate = locate_in_rig, .refused = why_not_a_rig};
//     edit::change(rigs, "rig.set", request, answer);
export module hanim.studio:changes;

import std;
import meng.agent;
import mlibs.json;

export namespace hanim::studio::edit {

// A node's place in its document: its pointer, and the array what goes inside it goes into (none: nothing does).
struct Located {
    std::string                pointer;
    std::optional<std::string> inside;
};

struct JsonSubject {
    std::string_view      name;       // the operations' prefix: "machine" for machine.set …
    std::string_view      suffix;     // a document's file name ends so: ".machine.xdef.json"
    std::filesystem::path directory;  // empty: requests name their file alone (no designed nodes)
    // An address below a document's stem ("upper" of "arm/bones/upper" is in `inside`) to its place.
    std::function<std::expected<Located, std::string>(const mlibs::json::Node& root, const std::string& stem, std::span<const std::string> inside)> locate;
    // Why a text is not a document of the kind (nothing: it reads).
    std::function<std::optional<std::string>(std::string_view text, std::string_view file)> refused;
};

// `value` (JSON text) at `pointer` in a document that has no null values, spliced by mlibs.ts:source: `null` takes a
// member out (an absent one stays absent) and is refused for an element.
[[nodiscard]] std::expected<std::string, std::string> assign(std::string_view text, std::string_view pointer, std::string_view value);

// One of `<name>.set`, `.insert`, `.remove`, `.move` (the catalogs' shared form; see machine.ops.xdef.ts).
void change(const JsonSubject& subject, std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer);

}  // namespace hanim::studio::edit
