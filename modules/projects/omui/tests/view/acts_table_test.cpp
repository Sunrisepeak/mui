// How participants' acts are shown, as data (D-435): every kind the kernel tells has a motion of the framework's; a table
// put over a theme changes an entry whole and the way between acts field by field; of several entries that fit an act the
// nearest is taken; what is wrong in a table is said where it is, all of it, and nothing is put.
import std;
import omui.core;
import omui.view;
import meng.agent;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace omui;

namespace {

Value table(std::string_view json) {
    auto read = parse_json(json);
    expect(fatal(read.has_value())) << json;
    return std::move(*read);
}

}  // namespace

static UTest cases{"view.acts_table", [] {
    "every kind of act has a motion of its own; the way between them is a hand's"_test = [] {
        const Theme theme = Theme::light();
        for (const std::string_view kind : meng::agent::act_kind_names()) {
            expect(theme.acts.contains(kind)) << kind;
            expect(!theme.act(kind).hidden) << kind;
            expect(theme.act(kind) == theme.acts.find(kind)->second);
        }
        expect(theme.act("set") != theme.act("insert") && theme.act("insert") != theme.act("remove") && theme.act("select") != theme.act("look"));
        expect(theme.act("undo").reversed);
        // What the kernel tells as a kind and is not like it: a claim let go is no claim drawn.
        expect(theme.act("hold", "release").pieces.empty() && !theme.act("hold", "release").hidden && theme.act("run", "begin").hidden);
        expect(theme.travel.trail == "line" && theme.travel.least < theme.travel.most);
    };

    "the nearest entry: one act by its number, its operation, a family of them, its kind; for the participant, their role, anyone"_test = [] {
        Theme theme = Theme::light();
        const auto put = put_acts(theme, table(R"({
            "set": {"pieces": [{"draw": "wash"}]},
            "set@reviewer": {"pieces": [{"draw": "underline"}]},
            "set:agent:ada": {"pieces": [{"draw": "corners"}]},
            "document.*": {"pieces": [{"draw": "ring"}]},
            "document.align.*": {"pieces": [{"draw": "M0 .5 H1"}]},
            "document.align.left": "none",
            "#41": {"hand": "bounce"},
            "release": {"hand": "nudge"},
            "travel": {"most": 0.3, "trail": "shadow"}})"));
        expect(fatal(put.has_value())) << (put ? std::string() : put.error().front().message);
        const auto draws = [&](const ActMotion& motion) { return motion.pieces.empty() ? motion.hidden ? std::string("nothing") : motion.hand : motion.pieces.front().draw; };
        expect(eq(draws(theme.act("set")), std::string("wash")));
        expect(eq(draws(theme.act("set", "", "agent:bo", "reviewer")), std::string("underline")));
        expect(eq(draws(theme.act("set", "", "agent:ada", "reviewer")), std::string("corners")));
        expect(eq(draws(theme.act("set", "document.set")), std::string("ring"))) << "an operation's before its kind's";
        expect(eq(draws(theme.act("move", "document.align.top")), std::string("M0 .5 H1"))) << "the longest family";
        expect(eq(draws(theme.act("move", "document.align.left")), std::string("nothing")));
        expect(eq(draws(theme.act("set", "document.align.left", "agent:ada", "", 41)), std::string("bounce")));
        expect(eq(draws(theme.act("hold", "release")), std::string("nudge"))) << "a request of the kernel's own";
        // An operation's own motion is of it done: one refused or waiting for a person looks like that.
        expect(theme.act("refuse", "document.set") == theme.act("refuse") && theme.act("ask", "document.align.left") == theme.act("ask"));
        expect(theme.act("say", "approve") != theme.act("say") && theme.act("refuse", "approve") == theme.act("refuse")) << "a person's yes, and their no";
        expect(eq(draws(theme.act("no-such-kind")), std::string("press"))) << "a kind unknown here: the pointer alone";
        const Theme plain = Theme::light();
        expect(theme.travel.most == 0.3f && theme.travel.trail == "shadow" && theme.travel.least == plain.travel.least && theme.travel.bend == plain.travel.bend);
        expect(theme.act("insert") == plain.act("insert"));
    };

    "a piece may be an icon of the style's by the pointer, by its name; one it has not is refused with those it has"_test = [] {
        Theme theme = Theme::light();
        expect(put_acts(theme, table(R"({"look": {"pieces": ["icon:eye", "handles"]}})")).has_value());
        expect(act_icon(theme.act("look").pieces.front().draw) == "eye" && act_icon("handles").empty());
        const auto none = put_acts(theme, table(R"({"look": {"pieces": ["icon:nothing"]}})"));
        expect(fatal(!none.has_value()));
        expect(none.error().front().pointer == "/look/pieces/0/draw" && none.error().front().hint.contains("eye")) << none.error().front().hint;
    };

    "every mistake at its pointer, and nothing put"_test = [] {
        Theme theme = Theme::light();
        const auto put = put_acts(theme, table(R"({
            "sett": {},
            "#4a": {},
            "set": {"hand": "wave", "pieces": [{"draw": "square"}, {"play": "wobbel"}, {"play": "write_in", "lasts": "long"}, 3], "sounds": "tick"},
            "look": "hidden",
            "travel": {"trail": "ghost", "least": 0.5, "most": 0.2}})"));
        expect(fatal(!put.has_value()));
        std::vector<std::string> at;
        for (const ActsProblem& problem : put.error()) at.push_back(problem.pointer);
        std::ranges::sort(at);
        expect(eq(at, (std::vector<std::string>{"/#4a", "/look", "/set/hand", "/set/pieces/0/draw", "/set/pieces/1/play", "/set/pieces/2/lasts", "/set/pieces/3", "/set/sounds", "/sett", "/travel/most",
                                                "/travel/trail"})));
        const Theme plain = Theme::light();
        expect(theme.acts == plain.acts && theme.travel == plain.travel);
        expect(!put_acts(theme, Value("none")).has_value()) << "a table is an object";
    };
}};
