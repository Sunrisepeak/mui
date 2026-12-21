// mlibs.statechart.json: a chart read from its JSON runs as one built in code; written back, it reads as the same
// chart; every problem at its pointer, line and column, with what to write instead.
import std;
import mcpplibs.mtest;
import mlibs.json;
import mlibs.statechart.json;

using namespace mcpplibs::mtest;
namespace sc = mlibs::statechart;

namespace {

constexpr std::string_view button = R"({
  "inputs": [{ "name": "hovered", "type": "boolean" }, { "name": "speed", "type": "number", "initial": 0.5 },
             { "name": "press", "type": "trigger" }],
  "events": ["reset"],
  "states": [
    { "name": "idle" },
    { "name": "on", "initial": "high", "states": [{ "name": "low" }, { "name": "high" }] },
    { "name": "both", "parallel": true, "states": [
      { "name": "left", "states": [{ "name": "l0" }] },
      { "name": "right", "states": [{ "name": "r0" }] } ] }
  ],
  "transitions": [
    { "from": "idle", "to": "on", "when": { "input": "hovered", "is": true } },
    { "from": "on", "to": "idle", "when": { "all": [{ "input": "speed", "<": 1 }, { "not": { "input": "hovered", "is": true } }] }, "after": 0.25 },
    { "from": "high", "to": "both", "when": { "any": [{ "input": "press", "fired": true }, { "input": "speed", ">=": 9.5 }] } },
    { "from": "both", "to": "idle", "when": false },
    { "from": "*", "to": "idle", "on": "reset" }
  ]
})";

}  // namespace

UTest cases{"statechart json", [] {
    "a chart read from its JSON runs: inputs, events, nesting, regions, dwells"_test = [] {
        auto chart = sc::read(button);
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        if (!chart) return;
        const auto state = [&](std::string_view name) { return *chart->state(name); };
        sc::Run run(*chart);
        expect(run.active(state("idle")) && eq(run.value(*chart->input("speed")), 0.5));
        run.set(*chart->input("hovered"), 1);
        expect(run.active(state("on")) && run.active(state("high"))) << "its initial child, as the JSON says";
        run.fire(*chart->input("press"));
        expect(run.active(state("both")) && run.active(state("l0")) && run.active(state("r0")));
        run.advance(sc::flicks(10));
        expect(run.active(state("both"))) << "`false` never holds";
        run.set(*chart->input("hovered"), 0);
        run.send(*chart->event("reset"));
        expect(run.active(state("idle"))) << "from every other state, on its event";
    };

    "written back, a chart reads as the same chart: the same text again"_test = [] {
        auto chart = sc::read(button);
        expect(chart.has_value());
        if (!chart) return;
        const std::string once = sc::write(*chart);
        auto again = sc::read(once, "written.json");
        expect(again.has_value()) << (again ? "" : again.error().text());
        if (!again) return;
        expect(sc::write(*again) == once) << once;
        // The two charts run alike.
        sc::Run a(*chart), b(*again);
        for (auto* run : {&a, &b}) {
            run->set(*chart->input("hovered"), 1);
            run->advance(sc::flicks(1));
            run->set(*chart->input("hovered"), 0);
            run->advance(sc::flicks(2));
        }
        expect(a.digest() == b.digest());
    };

    "a choice and an internal transition read and written back the same (CV1.1)"_test = [] {
        constexpr std::string_view gesture = R"({"inputs":[{"name":"hit.kind","type":"choice","choices":["workspace","note"],"initial":"note"}],)"
                                             R"("events":["down","move"],"states":[{"name":"idle"},{"name":"dragging"}],)"
                                             R"("transitions":[{"from":"idle","to":"dragging","on":"down","when":{"input":"hit.kind","==":"workspace"}},)"
                                             R"({"from":"dragging","on":"move"}]})";
        auto chart = sc::read(gesture, "gesture.json");
        expect(fatal(chart.has_value())) << (chart ? "" : chart.error().text());
        const auto kind = *chart->input("hit.kind");
        expect(chart->initial(kind) == 2.0 && chart->transitions()[1].internal);
        expect(sc::write(*chart) == gesture) << sc::write(*chart);
        const auto refused = [](std::string_view text) {
            const auto read = sc::read(text, "x.json");
            return read ? std::string() : read.error().text();
        };
        expect(refused(R"({"inputs":[{"name":"k","type":"choice","choices":["a"]}],"states":[{"name":"s"},{"name":"t"}],)"
                       R"("transitions":[{"from":"s","to":"t","when":{"input":"k","==":"b"}}]})")
                   .contains("one of its names"));
        expect(refused(R"({"states":[{"name":"s"}],"transitions":[{"from":"s"}]})").contains("internal"));
    };

    "each problem at its pointer, line and column, with its fix"_test = [] {
        const auto problem = [](std::string_view text) {
            auto chart = sc::read(text, "x.json");
            expect(!chart.has_value());
            return chart ? std::string() : chart.error().text();
        };
        const std::string unknown_key = problem(R"({ "states": [{ "name": "a", "colour": 1 }] })");
        expect(unknown_key.contains("x.json:1:") && unknown_key.contains("/states/0/colour") && unknown_key.contains("`colour` is not a key of a state") &&
               unknown_key.contains("`name`"))
            << unknown_key;
        const std::string bad_input = problem(R"({ "states": [{ "name": "a" }, { "name": "b" }],
  "transitions": [{ "from": "a", "to": "b", "when": { "input": "missing", "is": true } }] })");
        expect(bad_input.contains("x.json:2:") && bad_input.contains("/transitions/0/when/input") && bad_input.contains("name one of `inputs`")) << bad_input;
        const std::string bad_type = problem(R"({ "inputs": [{ "name": "n", "type": "integer" }], "states": [{ "name": "a" }] })");
        expect(bad_type.contains("/inputs/0/type") && bad_type.contains("`boolean`, `number`, `trigger` or `choice`")) << bad_type;
        const std::string trigger_compared = problem(R"({ "inputs": [{ "name": "t", "type": "trigger" }], "states": [{ "name": "a" }, { "name": "b" }],
  "transitions": [{ "from": "a", "to": "b", "when": { "input": "t", ">": 0 } }] })");
        expect(trigger_compared.contains("statechart.format") && trigger_compared.contains("only `fired`")) << trigger_compared;
        const std::string no_states = problem(R"({ "inputs": [] })");
        expect(no_states.contains("without `states`")) << no_states;
        const std::string malformed = problem(R"({ "states": [ )");
        expect(malformed.contains("x.json:1:")) << malformed;
    };
    "a domain's own keys beside the chart's: read through, any other still refused"_test = [] {
        constexpr std::array<std::string_view, 1> chart_keys{"sources"}, state_keys{"play"}, transition_keys{"fade"};
        const auto document = mlibs::json::Document::parse(R"({ "sources": ["a"], "states": [{ "name": "a", "play": { "source": "a" } }, { "name": "b" }],
  "transitions": [{ "from": "a", "to": "b", "fade": 0.2 }] })", "x.json");
        expect(document.has_value());
        if (!document) return;
        const mlibs::statechart::Also also{.chart = chart_keys, .state = state_keys, .transition = transition_keys};
        const auto chart = mlibs::statechart::read(*document, document->root(), also);
        expect(chart.has_value()) << (chart ? "" : chart.error().text());
        const auto refused = mlibs::statechart::read(*document, document->root());
        expect(!refused && refused.error().text().contains("`sources` is not a key of a chart")) << "without them: refused";
    };
}};
