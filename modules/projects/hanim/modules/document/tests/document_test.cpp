// hanim.document alone, as a page's player has it (no extensions): a document read, made and recorded at any moment in
// any order; every problem at once, each where it is; a formula, a graph and a world refused with what to do instead.
import std;
import hanim.document;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace document = hanim::document;
using hanim::seconds;

namespace {

constexpr std::string_view ball = R"json({"version": 1, "size": [320, 200], "objects": [
    {"id": "ball", "shape": {"circle": 20}, "fill": "#ff8800", "at": [40, 100]},
    {"id": "box", "shape": {"rect": [40, 20]}, "fill": "#2288ff", "at": [200, 60]}],
  "program": {"do": "sequence", "items": [{"do": "move_to", "object": "ball", "to": [240, 100], "duration": 1, "ease": "linear"},
                                          {"do": "fade_out", "object": "box", "duration": 0.5}]}})json";

bool says(const document::Problems& problems, std::string_view where, std::string_view text) {
    return std::ranges::any_of(problems, [&](const document::Problem& problem) { return problem.where == where && problem.text.contains(text); });
}

// The document at a moment: its display list, as bytes.
std::string at(document::Player& player, double time) {
    mrender::DisplayList list;
    const auto recorded = player.record(seconds(time), list);
    expect(recorded.has_value()) << (recorded ? "" : recorded.error());
    return mrender::encode(list);
}
std::optional<document::Player> opened(std::string_view text) {
    auto read = document::read(text, {});
    if (!(expect(read.has_value()) << (read ? "" : document::to_text(read.error())))) return std::nullopt;
    auto player = document::Player::open(std::move(*read));
    if (!(expect(player.has_value()) << (player ? "" : document::to_text(player.error())))) return std::nullopt;
    return std::move(*player);
}

}  // namespace

UTest cases{"hanim.document", [] {
    "a document made and recorded with no extensions: any moment, in any order, the same"_test = [] {
        auto player = opened(ball);
        expect(fatal(player.has_value()));
        expect(eq(player->duration().count(), 1.5));
        const std::string start = at(*player, 0), middle = at(*player, 0.5), end = at(*player, 1.5);
        expect(start != middle && middle != end);
        expect(at(*player, 0.5) == middle && at(*player, 0) == start) << "back and forth: the same lists";
        expect(at(*player, -1) == start && at(*player, 9) == end) << "held at the program's ends";
        auto another = opened(ball);
        expect(fatal(another.has_value()));
        expect(at(*another, 0.5) == middle) << "another player, straight to the moment";
    };

    "every problem at once, each where it is"_test = [] {
        const auto read = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": -1}, "fill": "#zz"}],
                                                 "program": {"do": "move_to", "object": "b", "to": [1, 2]}})json", {});
        expect(fatal(!read.has_value()));
        expect(std::ranges::count_if(read.error(), [](const auto& problem) { return problem.where.starts_with("/objects/0"); }) == 2 &&
               std::ranges::any_of(read.error(), [](const auto& problem) { return problem.where.starts_with("/program"); }))
            << document::to_text(read.error());
    };

    "without a host's extensions a formula, a graph and a surface are refused where they are, saying what to do"_test = [] {
        const auto formula = document::read(R"json({"version": 1, "objects": [{"id": "f", "shape": {"formula": {"latex": "x^2"}}}]})json", {});
        expect(!formula && says(formula.error(), "/objects/0/shape/formula/latex", "draw it as a path")) << (formula ? "read" : document::to_text(formula.error()));
        const auto graph = document::read(R"json({"version": 1, "objects": [{"id": "g", "shape": {"graph": {"functions": [{"y": "x^2"}]}}}]})json", {});
        expect(!graph && says(graph.error(), "/objects/0/shape/graph/functions/0/y", "draw it as paths")) << (graph ? "read" : document::to_text(graph.error()));
        const auto character = document::read(R"json({"version": 1, "objects": [], "world": {"nodes": [{"id": "n", "mesh": {"gltf": "fox.glb"}, "character": {"plays": [{"clip": "Walk"}]}}]}, "program": {"do": "wait", "duration": 1}})json", {});
        expect(!character && says(character.error(), "/world/nodes/0/character", "a host with a 3D scene")) << (character ? "read" : document::to_text(character.error()));
        const auto world = document::read(R"json({"version": 1, "objects": [], "world": {"nodes": [{"id": "n", "mesh": {"box": [1, 1, 1]}}]}, "program": {"do": "wait", "duration": 1}})json", {});
        expect(fatal(world.has_value())) << (world ? "" : document::to_text(world.error()));
        auto engine = hanim::Engine::make();
        const auto built = document::build(*engine, *world, {});
        expect(!built && says(built.error(), "/world", "a host with a 3D scene")) << (built ? "made" : document::to_text(built.error()));
    };
}};
