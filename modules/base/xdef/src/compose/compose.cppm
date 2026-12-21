// mlibs.xdef.compose — a declared document made of others (D-389; the world plan §5.2), by stable ids: what the
// world, a view, a hanim document and a theme are composed with. An object, at any depth, may name:
//
//   "$from": "crate.world.xdef.json"     an instance of another document: its content first, this object's over it
//   "$layers": ["night.world.xdef.json"]  documents laid over that, weakest first, each composed itself
//   "$override": [{ "id": "door", … }]    fields set on the entry with that id, wherever it is below this object
//   "$variants": { "damaged": [ … ] }     named sets of overrides, applied when a reader chooses them
//   { "$lazy": "room-2.world.xdef.json" } a part left as it is until a reader asks for it (`expand`)
//
// From weakest to strongest: `$from`, the layers, the object itself, its overrides, the chosen variants. Objects
// merge member by member; arrays whose elements all have an `id` merge by id (an entry `"$remove": true` takes one
// out), others are replaced. The keys are `$`-marked, as `$format` is, so no kind's own field is taken for one. Every
// value answers where it was written: the file, the pointer there, and how it came (`from`, `layer`, `document`,
// `override`, `variant:<name>`, `lazy`) — with mlibs.ts:source, the line and column too.
export module mlibs.xdef.compose;

import std;
import mlibs.json;

export namespace mlibs::xdef::compose {

// Where a composed value was written, and how it came into the composition.
struct Origin {
    std::string file, pointer, how;
};

struct Options {
    // A document's text by the name another names it with; nothing when there is none (the reader resolves
    // names: a directory, a pack, an asset store; a data module evaluated to its snapshot).
    std::function<std::optional<std::string>(std::string_view file)> read;
    // The variants chosen, applied in this order wherever a document declares one by that name.
    std::vector<std::string> variants;
};

class Composed {
public:
    // The document `file` composed. Error: a document that cannot be read or does not parse, one that names itself
    // through `$from` or `$layers`, an override naming an id no entry has, a chosen variant no document declares.
    [[nodiscard]] static std::expected<Composed, std::string> of(std::string_view file, const Options& options);

    // The composed document as JSON, the composition's own keys gone (a snapshot keeps its `$format`).
    [[nodiscard]] std::string json() const;
    // Where the value at `pointer` (of the composed document's value) was written.
    [[nodiscard]] std::optional<Origin> origin(std::string_view pointer) const;
    // The pointers of the parts still left to load, in document order.
    [[nodiscard]] std::vector<std::string> lazy() const;
    // The part at `pointer` loaded and composed in place. Error: no part is left to load there, or its document's.
    [[nodiscard]] std::expected<void, std::string> expand(std::string_view pointer);

    struct Value;

private:
    Composed() = default;
    std::shared_ptr<Value> root_;
    std::string format_, kind_;  // a snapshot's wrapper, when the document was one
    Options options_;
};

struct Composed::Value {
    enum class Kind : std::uint8_t { null, scalar, array, object };
    Kind kind = Kind::null;
    std::string scalar;  // a scalar's JSON text
    std::vector<std::pair<std::string, Value>> members;
    std::vector<Value> items;
    Origin origin;
};

}  // namespace mlibs::xdef::compose
