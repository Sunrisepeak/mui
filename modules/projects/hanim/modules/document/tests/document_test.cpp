// hanim.document alone, as a page's player has it (no extensions): a document read, made and recorded at any moment in
// any order; every problem at once, each where it is; a formula, a graph and a world refused with what to do instead.
import std;
import hanim.document;
import mcpplibs.mtest;
import mlibs.testing;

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

    "a fill between colours, an emitter and a view are functions of time: the same lists in any order; the view moves all but what is pinned"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "ball", "shape": {"circle": 20}, "fill": {"radial": [0, 0, 20], "stops": ["#ffffff", "#ff8800"]}, "at": [40, 100]},
            {"id": "frame", "shape": {"rect": [300, 4]}, "fill": "#2288ff", "at": [160, 190], "pinned": true}],
          "emitters": [{"on": "ball", "rate": 60, "life": 0.5, "speed": [20, 10], "size": [4, 0], "color": "#ffcc66"},
                       {"at": [160, 100], "start": "there", "count": 24, "gravity": [0, 200]}],
          "program": {"do": "sequence", "items": [{"do": "move_to", "object": "ball", "to": [240, 100], "duration": 1, "ease": "linear"}, {"do": "marker", "name": "there"},
                                                  {"do": "view_to", "at": [240, 100], "zoom": 4, "degrees": 30, "duration": 1}]}})json");
        expect(fatal(player.has_value()));
        std::map<double, std::string> kept;
        for (const double time : {0.0, 0.5, 1.2, 1.6, 2.0}) kept[time] = at(*player, time);
        for (const double time : {2.0, 0.5, 1.6, 0.0, 1.2}) expect(at(*player, time) == kept[time]) << time;
        mrender::DisplayList before, after;
        expect(fatal(player->record(seconds(0.99), before).has_value() && player->record(seconds(1.2), after).has_value()));
        const auto circles = [](const mrender::DisplayList& list) { return std::ranges::count_if(list.commands(), [](const mrender::Command& each) { return std::holds_alternative<mrender::FillRoundRect>(each); }); };
        expect(circles(after) >= 24 && circles(after) > circles(before)) << "the burst begins at its marker: " << circles(before) << ", " << circles(after);
    };

    "time turned back: what no later step moves is as it was, to the bit, its particles with it; what a later step moves goes on"_test = [] {
        auto player = opened(R"json({"version": 1, "size": [320, 200], "objects": [
            {"id": "ball", "shape": {"circle": 20}, "fill": "#ff8800", "at": [40, 40]},
            {"id": "word", "shape": {"rect": [80, 10]}, "fill": "#ffffff", "at": [160, 180]}],
          "emitters": [{"on": "ball", "rate": 90, "life": 0.6, "speed": 30, "size": 4, "color": "#ffcc66"}],
          "program": {"do": "sequence", "items": [
            {"do": "move_to", "object": "ball", "to": [40, 160], "duration": 1, "ease": "in_quad"},
            {"do": "move_to", "object": "ball", "to": [240, 160], "duration": 1},
            {"do": "parallel", "items": [{"do": "rewind", "to": 0.25, "duration": 1, "ease": "linear"}, {"do": "fade_in", "object": "word", "duration": 1}]}]}})json");
        expect(fatal(player.has_value()));
        expect(eq(player->duration().count(), 3.0));
        // At the rewind's end the stage is the one of its moment, and the word that time went on for.
        const std::string there = at(*player, 0.25), back = at(*player, 3.0);
        mrender::DisplayList then, now;
        expect(fatal(player->record(seconds(0.25), then).has_value() && player->record(seconds(3), now).has_value()));
        expect(now.commands().size() > then.commands().size()) << "the word is there now";
        expect(back != there && at(*player, 2.5) != back);
        // Half way back it is at (2 + 0.25) / 2: the same list there, the word apart.
        expect(at(*player, 2.5) != at(*player, 1.125)) << "the word comes in as the rest goes back";
        const auto unknown = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"circle": 5}, "fill": "#fff"}], "program": {"do": "rewind", "to": "nowhere"}})json", {});
        expect(fatal(unknown.has_value()));
        const auto refused = document::Player::open(*unknown);
        expect(!refused.has_value() && says(refused.error(), "/program/to", "no marker `nowhere`"));
    };

    "words are set by a host with fonts: here they are refused with the way out; what is misspelt in the rest is said where it is"_test = [] {
        const auto read = document::read(R"json({"version": 1, "objects": [{"id": "a", "shape": {"text": "hanim"}, "fill": {"linear": [[0, 0], [1, 0]], "stops": ["#fff"]}}],
          "emitters": [{"count": 3, "on": "b"}, {"speed": 1}], "look": {"bloom": {"radios": 3}},
          "program": {"do": "pop_in", "object": "a", "each": 0.1}})json", {});
        expect(fatal(!read.has_value()));
        expect(says(read.error(), "/objects/0/shape/text", "host with fonts") && says(read.error(), "/objects/0/fill/stops", "two colours") && says(read.error(), "/emitters/0/on", "no object `b`") &&
               says(read.error(), "/emitters/1", "somewhere") && says(read.error(), "/look/bloom/radios", "not a field") && says(read.error(), "/program/each", "split"))
            << document::to_text(read.error());
    };

    "steps one inside another without end are refused at their place, not run out of stack"_test = [] {
        const auto times = [](std::string_view piece, int count) {
            std::string out;
            for (int n = 0; n < count; ++n) out += piece;
            return out;
        };
        const auto nested = [&](int depth) {
            return mlibs::testing::on_small_stack([&] { return hanim::document::read(R"({"version":1,"objects":[{"id":"a","shape":{"circle":4},"fill":"#fff"}],"program":)" + times(R"({"do":"sequence","items":[)", depth) +
                                             R"({"do":"pulse","object":"a"})" + times("]}", depth) + "}",
                                         {}); });
        };
        for (const int depth : {100000, 200, 34}) {
            const auto deep = nested(depth);
            expect(!deep && hanim::document::to_text(deep.error()).contains("deep")) << depth << ": " << (deep ? "read" : hanim::document::to_text(deep.error()));
        }
        const auto most = nested(30);
        expect(fatal(most.has_value())) << (most ? "" : hanim::document::to_text(most.error()));
        expect(mlibs::testing::on_small_stack([&] { return hanim::document::Player::open(*most).has_value(); }));
    };
}};
