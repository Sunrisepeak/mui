// mlibs.svg: a document read into its elements in order, attributes as written, ids; lengths in
// every unit and percentages of the viewport; transform lists; the root's viewport and viewBox
// fitted; nested viewports; each shape's outline as SVG defines it; refusals and problems at
// their lines and columns.
import std;
import mcpplibs.mtest;
import mlibs.testing;
import mlibs.geom;
import mlibs.svg;

using namespace mcpplibs::mtest;
namespace svg = mlibs::svg;
namespace geom = mlibs::geom;

namespace {

bool close_to(double got, double want, double within = 1e-9) {
    return std::abs(got - want) <= within;
}

bool same(const geom::AffineD& got, const geom::AffineD& want, double within = 1e-9) {
    return close_to(got.a, want.a, within) && close_to(got.b, want.b, within) &&
           close_to(got.c, want.c, within) && close_to(got.d, want.d, within) &&
           close_to(got.e, want.e, within) && close_to(got.f, want.f, within);
}

// The outline's points, written out for a comparison.
std::string points_of(const geom::PathData& path) {
    std::string out;
    for (const auto& point : path.points)
        out += std::format("{} {};", point.x, point.y);
    return out;
}

constexpr std::string_view elements_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="200" height="100">
  <g id="group" fill="red">
    <rect id="box" x="1" y="2" width="3" height="4"/>
    <circle cx="5" cy="6" r="7"/>
  </g>
  <use xlink:href="#box" x="10"/>
  <title>A drawing</title>
  <mystery a="b"/>
</svg>)svg";

constexpr std::string_view units_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="300" height="400" viewBox="0 0 200 100">
  <rect width="1in" height="2cm" x="10%" y="50%" rx="3pt" ry="1pc"/>
</svg>)svg";

constexpr std::string_view viewports_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="200" height="100" viewBox="0 0 50 50">
  <g transform="translate(5 5)">
    <svg x="10" y="10" width="20" height="20" viewBox="0 0 10 10">
      <rect width="1" height="1"/>
    </svg>
  </g>
</svg>)svg";

constexpr std::string_view shapes_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
  <rect x="1" y="2" width="10" height="20"/>
  <rect width="10" height="20" rx="2"/>
  <rect width="10" height="20" rx="50"/>
  <circle cx="10" cy="10" r="5"/>
  <ellipse cx="10" cy="10" rx="4"/>
  <line x1="1" y1="2" x2="3" y2="4"/>
  <polyline points="0,0 10,0 10 10 5"/>
  <polygon points="0 0 10 0 10 10"/>
  <path d="M0 0 L10 0 L10 10 Z"/>
  <rect width="0" height="10"/>
  <circle r="0"/>
</svg>)svg";

constexpr std::string_view problems_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 -1 10">
  <rect width="-5" height="1" transform="spin(3)"/>
  <path d="M0 0 L10 0 L10 x"/>
  <polygon points="0 0 1 1 2"/>
  <circle id="a" r="1"/><circle id="a" r="2"/>
  <line x1="one"/>
</svg>)svg";

}  // namespace

static UTest reading{
    "svg.read", [] {
        "elements in document order, attributes as written, ids, character data"_test = [] {
            const auto document = svg::read(elements_text);
            expect(document.has_value());
            if (!document)
                return;
            std::vector<std::string> kinds;
            for (const auto& element : document->elements)
                kinds.emplace_back(svg::name_of(element.kind));
            expect(kinds ==
                   std::vector<std::string>{"svg", "g", "rect", "circle", "use", "title", "other"});
            expect(document->find("box") == 2 && document->find("group") == 1 &&
                   document->find("none") == svg::none);
            expect(document->elements[2].parent == 1 &&
                   document->elements[1].children == std::vector<std::size_t>{2, 3});
            expect(document->elements[4].attribute("href") ==
                   std::optional<std::string_view>("#box"));
            expect(eq(document->elements[5].text, std::string("A drawing")));
            expect(eq(document->elements[6].name, std::string("mystery")) &&
                   document->elements[6].attribute("a") == std::optional<std::string_view>("b"))
                << "an element SVG does not define: kept with its attributes";
            expect(document->elements[2].where.line == 3 && document->elements[2].where.column == 5)
                << std::format("{}:{}", document->elements[2].where.line,
                               document->elements[2].where.column);
            expect(document->problems.empty());
        };

        "lengths in every unit, percentages of the viewport, transform lists"_test = [] {
            const auto length = [](std::string_view text) { return svg::parse_length(text); };
            expect(length("12") && length("12")->unit == svg::Length::Unit::none);
            expect(length("-1.5e1mm") && close_to(length("-1.5e1mm")->value, -15) &&
                   length("-1.5e1mm")->unit == svg::Length::Unit::mm);
            expect(length(".5%") && length(".5%")->unit == svg::Length::Unit::percent);
            expect(!length("12 px") && !length("px") && !length("1.2.3"));
            const auto document = svg::read(units_text);
            expect(document.has_value());
            if (!document)
                return;
            expect(close_to(document->length_of(1, "width", 'x'), 96) &&
                   close_to(document->length_of(1, "height", 'y'), 96 / 2.54 * 2));
            expect(close_to(document->length_of(1, "x", 'x'), 20) &&
                   close_to(document->length_of(1, "y", 'y'), 50))
                << "percentages of the viewBox, the viewport's user space";
            expect(close_to(document->length_of(1, "rx", 'x'), 4) &&
                   close_to(document->length_of(1, "ry", 'y'), 16));
            const auto translate = svg::parse_transform("translate(10,20)");
            expect(translate && same(*translate, {1, 0, 0, 1, 10, 20}));
            const auto composed = svg::parse_transform(" translate(10) scale(2 3) ");
            expect(composed && same(*composed, {2, 0, 0, 3, 10, 0}));
            const auto turned = svg::parse_transform("rotate(90 10 10)");
            expect(turned && same(*turned, {0, 1, -1, 0, 20, 0}, 1e-12)) << "about (10, 10)";
            const auto skewed = svg::parse_transform("skewX(45)");
            expect(skewed && close_to(skewed->c, 1.0, 1e-12));
            const auto matrix = svg::parse_transform("matrix(1 2 3 4 5 6)");
            expect(matrix && same(*matrix, {1, 2, 3, 4, 5, 6}));
            expect(!svg::parse_transform("rotate()") && !svg::parse_transform("scale(1 2 3)") &&
                   !svg::parse_transform("spin(3)"));
        };

        "the root's viewport and viewBox fitted; a nested viewport; to the root"_test = [] {
            const auto document = svg::read(viewports_text);
            expect(document.has_value());
            if (!document)
                return;
            expect(close_to(document->width, 200) && close_to(document->height, 100) &&
                   document->view_box.has_value());
            if (!document->view_box)
                return;
            // The viewBox meets 200 × 100: scale 2, centred along x (50 spare each side).
            expect(same(svg::fit(*document->view_box, 200, 100), {2, 0, 0, 2, 50, 0}));
            expect(same(svg::fit(*document->view_box, 200, 100, {.slice = true}),
                        {4, 0, 0, 4, 0, -50}));
            expect(same(svg::fit(*document->view_box, 200, 100,
                                 {.align = svg::AspectRatio::Align::none}),
                        {4, 0, 0, 2, 0, 0}));
            // The rect: its nested viewport (at 10,10; 10 units in 20) inside the group's
            // translation.
            const auto to_root = document->to_root(3);
            expect(same(to_root, {4, 0, 0, 4, 80, 30}))
                << std::format("{} {} {} {} {} {}", to_root.a, to_root.b, to_root.c, to_root.d,
                               to_root.e, to_root.f);
            const auto unsized =
                svg::read(R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 30 40"/>)svg");
            expect(unsized && close_to(unsized->width, 30) && close_to(unsized->height, 40))
                << "no size: the viewBox's";
            const auto bare = svg::read(R"svg(<svg xmlns="http://www.w3.org/2000/svg"/>)svg");
            expect(bare && close_to(bare->width, 100) && close_to(bare->height, 100))
                << "neither: 100 × 100";
        };

        "each shape's outline as SVG defines it"_test = [] {
            const auto document = svg::read(shapes_text);
            expect(document.has_value());
            if (!document)
                return;
            const auto plain = document->outline(1);
            expect(plain && eq(points_of(*plain), std::string("1 2;11 2;11 22;1 22;")));
            const auto rounded = document->outline(2);
            expect(rounded && rounded->verbs.size() == 10 && rounded->points.front().x == 2 &&
                   rounded->points.front().y == 0)
                << "ry takes rx";
            const auto capped = document->outline(3);
            expect(capped && capped->points.front().x == 5) << "rx at most half the width";
            const auto circle = document->outline(4);
            expect(circle && circle->verbs.size() == 6 && circle->points.front().x == 15 &&
                   circle->points.front().y == 10);
            const auto ellipse = document->outline(5);
            expect(ellipse && ellipse->points[3].y == 14) << "an absent ry takes rx (SVG 2)";
            const auto line = document->outline(6);
            expect(line && eq(points_of(*line), std::string("1 2;3 4;")));
            const auto polyline = document->outline(7);
            expect(polyline && eq(points_of(*polyline), std::string("0 0;10 0;10 10;")) &&
                   polyline->verbs.back() != geom::PathVerb::close);
            const auto polygon = document->outline(8);
            expect(polygon && polygon->verbs.back() == geom::PathVerb::close);
            const auto path = document->outline(9);
            expect(path && path->verbs.size() == 4);
            expect(!document->outline(10) && !document->outline(11)) << "not drawn";
            expect(!document->outline(0)) << "the root is no shape";
        };

        "refused: not XML, a root that is not <svg>; problems kept at their lines and columns"_test =
            [] {
                const auto broken = svg::read("<svg>\n  <rect></svg>", "broken.svg");
                expect(!broken.has_value());
                if (!broken)
                    expect(broken.error().front().text().starts_with("broken.svg:2:"))
                        << broken.error().front().text();
                const auto html = svg::read("<html/>", "page.html");
                expect(!html && html.error().front().message.contains("not <svg>"));
                const auto document = svg::read(problems_text, "drawing.svg");
                expect(document.has_value());
                if (!document)
                    return;
                std::vector<std::string> said;
                for (const auto& problem : document->problems)
                    said.push_back(problem.text());
                for (const auto& line : said)
                    std::println("  {}", line);
                expect(eq(said.size(), std::size_t{7}));
                const auto has = [&](std::string_view part) {
                    return std::ranges::any_of(said, [&](const std::string& line) {
                        return line.contains(part);
                    });
                };
                expect(has("drawing.svg:1:") && has("viewBox") && has("drawing.svg:2:") &&
                       has("<rect>: a negative width") && has("not a transform list") &&
                       has("drawing.svg:3:") && has("<path>: its data breaks") &&
                       has("an odd count of coordinates") && has("the id \"a\" is taken already") &&
                       has("drawing.svg:6:3: <line>: x1=\"one\" is not a length") &&
                       has("drawing.svg:1:1: viewBox"));
                const auto drawn = document->outline(2);
                expect(drawn && drawn->verbs.size() == 2)
                    << "the path drawn up to where its data breaks";
                expect(!document->view_box) << "a viewBox with a negative width is left out";
                expect(document->find("a") == 4) << "the first keeps the id";
            };

        "a DOCTYPE's internal entities expanded, problems still where they are written; namespaces"_test =
            [] {
                constexpr std::string_view text = R"svg(<!DOCTYPE svg [
  <!ENTITY Box "<rect id='box' width='one' height='5'/>">
  <!ENTITY Wide "10">
]>
<svg xmlns="http://www.w3.org/2000/svg" xmlns:other="urn:x">
  <g transform="translate(&Wide; 0)">&Box;</g>
  <rect id="after" x="bad"/>
  <other:rect id="foreign" width="5" height="5"/>
</svg>)svg";
                const auto document = svg::read(text, "entities.svg");
                expect(document.has_value());
                if (!document)
                    return;
                const std::size_t box = document->find("box");
                expect(box != svg::none && document->elements[box].kind == svg::Kind::rect &&
                       document->length_of(box, "height", 'y') == 5)
                    << "the entity's element read as the document's own";
                expect(document->elements[document->elements[box].parent].transform.e == 10);
                std::vector<std::string> said;
                for (const auto& problem : document->problems)
                    said.push_back(problem.text());
                for (const auto& line : said)
                    std::println("  {}", line);
                expect(
                    std::ranges::
                        contains(said,
                                 std::string(
                                     "entities.svg:6:38: <rect>: width=\"one\" is not a length")))
                    << "at the reference to the entity";
                expect(
                    std::ranges::
                        contains(said, std::string(
                                           "entities.svg:7:3: <rect>: x=\"bad\" is not a length")))
                    << "after it, where it is written";
                const std::size_t foreign = document->find("foreign");
                expect(foreign != svg::none &&
                       document->elements[foreign].kind == svg::Kind::other &&
                       !document->outline(foreign))
                    << "an element of another namespace is no SVG shape";
                const auto loud = svg::read(R"svg(<!DOCTYPE svg [
  <!ENTITY a "&b;&b;&b;&b;&b;&b;&b;&b;&b;&b;">
  <!ENTITY b "&c;&c;&c;&c;&c;&c;&c;&c;&c;&c;">
  <!ENTITY c "&d;&d;&d;&d;&d;&d;&d;&d;&d;&d;">
  <!ENTITY d "&e;&e;&e;&e;&e;&e;&e;&e;&e;&e;">
  <!ENTITY e "&f;&f;&f;&f;&f;&f;&f;&f;&f;&f;">
  <!ENTITY f "&g;&g;&g;&g;&g;&g;&g;&g;&g;&g;">
  <!ENTITY g "&h;&h;&h;&h;&h;&h;&h;&h;&h;&h;">
  <!ENTITY h "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx">
]><svg xmlns="http://www.w3.org/2000/svg">&a;</svg>)svg");
                expect(!loud && loud.error().front().message.contains("expand past"))
                    << "entities that multiply are refused";
            };

        "<use>s of one another are refused past the elements and the depth allowed; a few, and a circle of them, drawn"_test = [] {
            const auto document = [](int groups, int each) {
                std::string out = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10"><defs><rect id="g0" width="5" height="5"/>)";
                for (int group = 1; group <= groups; ++group) {
                    out += std::format(R"(<g id="g{}">)", group);
                    for (int one = 0; one < each; ++one) out += std::format(R"(<use href="#g{}"/>)", group - 1);
                    out += "</g>";
                }
                return out + std::format(R"(</defs><use href="#g{}"/></svg>)", groups);
            };
            const auto many = svg::read(document(12, 10));  // a million million rectangles from 134 elements
            expect(!many && many.error().front().message.contains("draw more than")) << (many ? "read" : many.error().front().message);
            const auto deep = mlibs::testing::on_a_thread([&] { return svg::read(document(5000, 1)); });
            expect(!deep && deep.error().front().message.contains("nested deeper")) << (deep ? "read" : deep.error().front().message);
            const auto few = svg::read(document(3, 10));
            expect(fatal(few.has_value())) << (few ? "" : few.error().front().message);
            expect(std::ranges::count_if(few->drawn(), [&](const svg::Drawn& one) { return few->elements[one.element].kind == svg::Kind::rect; }) == 1000);
            const auto circle = svg::read(
                R"(<svg xmlns="http://www.w3.org/2000/svg"><g id="a"><use href="#b"/></g><g id="b"><use href="#a"/><rect width="1" height="1"/></g></svg>)");
            expect(fatal(circle.has_value())) << (circle ? "" : circle.error().front().message);
            expect(!circle->drawn().empty());
        };

        "groups one inside another without end are refused, not run out of stack"_test = [] {
        const auto times = [](std::string_view piece, int count) {
            std::string out;
            for (int n = 0; n < count; ++n) out += piece;
            return out;
        };
            const std::string head = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 10 10">)";
            const auto deep = mlibs::testing::on_a_thread([&] { return svg::read(head + times("<g>", 50000) + times("</g>", 50000) + "</svg>"); });
            expect(!deep && deep.error().front().message.contains("nested deeper")) << (deep ? "read" : deep.error().front().message);
            // As deep as is allowed: read, and drawn.
            const auto most = mlibs::testing::on_a_thread([&] { return svg::read(head + times("<g>", 1000) + R"(<rect width="5" height="5"/>)" + times("</g>", 1000) + "</svg>"); });
            expect(fatal(most.has_value())) << (most ? "" : most.error().front().message);
            const auto drawn = mlibs::testing::on_a_thread([&] { return most->drawn(); });
            expect(drawn.size() == 1002u) << drawn.size();
            // Through <use>s of one another too.
            std::string uses = R"(<g id="u0"><rect width="5" height="5"/></g>)";
            for (int n = 1; n < 300; ++n) uses += std::format(R"(<g id="u{}"><use href="#u{}"/></g>)", n, n - 1);
            const auto used = mlibs::testing::on_a_thread([&] { return svg::read(head + "<defs>" + uses + R"(</defs><use href="#u299"/></svg>)"); });
            expect(fatal(used.has_value())) << (used ? "" : used.error().front().message);
            const auto shown = mlibs::testing::on_a_thread([&] { return used->drawn(); });
            expect(shown.size() == 602u) << shown.size();  // the root, 300 uses, 300 groups, the rectangle
        };
    }};
