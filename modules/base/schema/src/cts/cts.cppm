// mlibs.schema.cts — the round trip a table promises (D-388; the world plan's WO2): what every reader of a component's
// values relies on, checked over any table (generated, or read from a snapshot). Its defaults written to JSON and read
// back are the same bytes; a field takes its bounds and refuses a value past them at its pointer, nothing written; a
// member no field has is refused; the fields two values differ in are those changed; a field checks a parameter of
// its type and refuses another.
//
//     mlibs::cts::against({.subject = "game.parts"}, [] {});   // or, as here:
//     mlibs::schema::cts::declare_roundtrip(game::components, {.subject = "game.parts"});
export module mlibs.schema.cts;

import std;
import mlibs.cts;
export import mlibs.schema;

export namespace mlibs::schema::cts {

inline constexpr std::string_view roundtrip_contract = "mlibs.schema.roundtrip@1";

// Every case over every component: mtest's conformance cases `<subject>/schema.<case>`.
void declare_roundtrip(std::span<const ComponentInfo> components, mlibs::cts::Against who, std::source_location at = std::source_location::current());

}  // namespace mlibs::schema::cts
