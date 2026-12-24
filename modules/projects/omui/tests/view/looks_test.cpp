// The least checks a design is looked at with (D-486, Runtime::look_problems): from the layout and the values drawn,
// no pixels — a text cut short, a node past its parent, an ink hard to read on what is under it, a press target under
// the smallest size beside another; and nothing where all is right.
import std;
import mlibs.text.harfbuzz;
import omui.view;
import mrender.text;
import mcpplibs.mtest;

using namespace omui;
using namespace mcpplibs::mtest;

namespace {

mlibs::text::FontCollection& fonts() {
    static mlibs::text::FontCollection collection = [] {
        mlibs::text::FontCollection result{mlibs::text::harfbuzz::shaper()};
        if (auto loaded = result.add_defaults(); !loaded) std::println("fonts: {}", loaded.error());
        return result;
    }();
    return collection;
}

std::vector<LookProblem> looked(Element page) {
    RuntimeOptions options;
    options.fonts = &fonts();
    options.size = {400, 300};
    Runtime rt(std::move(options));
    rt.mount("main", std::move(page));
    (void)rt.frame({seconds(0), {}});
    return rt.look_problems();
}

std::string said(const std::vector<LookProblem>& problems) {
    std::string out;
    for (const LookProblem& problem : problems) out += std::format("{} {}: {}\n", problem.kind, problem.node, problem.fact);
    return out;
}

const LookProblem* of(const std::vector<LookProblem>& problems, std::string_view kind, std::string_view node) {
    const auto found = std::ranges::find_if(problems, [&](const LookProblem& one) { return one.kind == kind && one.node == node; });
    return found == problems.end() ? nullptr : &*found;
}

Element pressed(std::string id, float size) {
    return box({.id = std::move(id), .width = Dim(size), .height = Dim(size), .background = Fill("#2563eb"), .on = {{"press", [](const Value&) {}}}});
}

}  // namespace

static UTest cases{"omui.view.looks", [] {
    "a page that is right: nothing is said"_test = [] {
        const auto problems = looked(column({.id = "page", .gap = 8.0f, .align = "start", .background = Fill("#ffffff")},
                                            {text({.id = "title", .text = std::string("A title"), .color = Fill("#111111")}),
                                             pressed("go", 32), pressed("stop", 32),
                                             // Small, and far from the others: the spacing lets it be.
                                             box({.id = "gap", .height = Dim(40)}), pressed("dot", 12)}));
        expect(problems.empty()) << said(problems);
    };

    "a node past its parent, said once for what is in it"_test = [] {
        const auto problems = looked(column({.id = "page", .width = Dim(100), .align = "start"},
                                            {row({.id = "wide", .width = Dim(160), .height = Dim(20)}, {box({.id = "in", .width = Dim(150), .height = Dim(10)})})}));
        const LookProblem* wide = of(problems, "outside", "main/wide");
        expect(fatal(wide != nullptr)) << said(problems);
        expect(wide->fact.contains("60 px past `main` on the right")) << wide->fact;
        expect(!of(problems, "outside", "main/wide/in")) << said(problems);
    };

    "a text cut short by its lines, and a word broken in a narrow box"_test = [] {
        const auto problems = looked(column({.id = "page", .align = "start"},
                                            {text({.id = "short", .text = std::string("one two three four five six seven eight nine ten"), .max_lines = 1, .width = Dim(90)}),
                                             text({.id = "broken", .text = std::string("incomprehensibility"), .width = Dim(40)})}));
        expect(of(problems, "cut", "main/short") != nullptr) << said(problems);
        const LookProblem* broken = of(problems, "cut", "main/broken");
        expect(fatal(broken != nullptr)) << said(problems);
        expect(broken->fact.contains("incomprehensibility")) << broken->fact;
    };

    "an ink hard to read on what is under it; the same ink large enough, and a readable one, are not said"_test = [] {
        const auto problems = looked(column({.id = "page", .gap = 4.0f, .align = "start", .background = Fill("#ffffff")},
                                            {text({.id = "faint", .text = std::string("faint words"), .color = Fill("#aaaaaa")}),
                                             text({.id = "clear", .text = std::string("clear words"), .color = Fill("#333333")}),
                                             text({.id = "large", .text = std::string("large words"), .color = Fill("#8a8a8a"), .size = 30.0f}),
                                             column({.id = "night", .background = Fill("#101010")},
                                                    {text({.id = "lost", .text = std::string("lost words"), .color = Fill("#333333")})})}));
        const LookProblem* faint = of(problems, "contrast", "main/faint");
        expect(fatal(faint != nullptr)) << said(problems);
        expect(faint->fact.contains("needs 4.5:1") && faint->fact.contains("#aaaaaa on #ffffff")) << faint->fact;
        expect(of(problems, "contrast", "main/night/lost") != nullptr) << said(problems);
        expect(!of(problems, "contrast", "main/clear") && !of(problems, "contrast", "main/large")) << said(problems);
    };

    "a press target under 24 px beside another"_test = [] {
        const auto problems = looked(row({.id = "page", .align = "start"}, {pressed("one", 16), pressed("two", 16)}));
        const LookProblem* one = of(problems, "small", "main/one");
        expect(fatal(one != nullptr)) << said(problems);
        expect(one->fact.contains("16x16")) << one->fact;
        expect(of(problems, "small", "main/two") != nullptr) << said(problems);
    };
}};
