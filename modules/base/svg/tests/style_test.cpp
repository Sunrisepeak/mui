// mlibs.svg's cascade: colours as CSS writes them; presentation attributes under style sheets under
// the style attribute, !important above all; selectors by specificity and order; inheritance and
// `inherit`; currentColor; font sizes in em and percentages and the lengths that follow them;
// values that are not valid, left out and said.
import std;
import mcpplibs.mtest;
import mlibs.geom;
import mlibs.svg;

using namespace mcpplibs::mtest;
namespace svg = mlibs::svg;
namespace geom = mlibs::geom;

namespace {

bool close_to(double got, double want, double within = 1e-6) {
    return std::abs(got - want) <= within;
}

// Within one 8-bit step: hsl() at 25% lightness is 127.5 of 255, 0x80 is 128.
bool colour_is(const geom::Color& got, std::uint32_t rgb, float alpha = 1) {
    const auto want = geom::Color::hex(rgb, alpha);
    constexpr double step = 1.0 / 255;
    return close_to(got.r, want.r, step) && close_to(got.g, want.g, step) &&
           close_to(got.b, want.b, step) && close_to(got.a, want.a, step);
}

constexpr std::string_view cascade_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
  <style>
    rect { fill: blue }
    .warm { fill: orange; stroke: red }
    #special { fill: green }
    g > rect.warm { stroke-width: 3 }
    svg rect + rect { opacity: 0.5 }
    [data-kind="x"] { stroke: purple !important }
    @media print { rect { fill: black } }
    rect:hover { fill: pink }
  </style>
  <g fill="red" stroke-width="2">
    <rect width="1" height="1" fill="yellow"/>
    <rect class="warm cosy" width="1" height="1"/>
    <rect id="special" class="warm" width="1" height="1" style="fill: teal"/>
    <rect id="loud" data-kind="x" width="1" height="1" style="stroke: lime; fill: navy !important"/>
    <circle r="1"/>
  </g>
</svg>)svg";

constexpr std::string_view inherit_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100" color="olive">
  <g font-size="20" opacity="0.5" stroke="currentColor" visibility="hidden" display="inline">
    <text font-size="1.5em" stroke-width="0.5em">a</text>
    <g opacity="inherit" font-size="50%">
      <rect width="2em" height="1ex" visibility="visible" fill="currentColor" color="#123456"/>
    </g>
    <g display="none"><circle r="1"/></g>
  </g>
</svg>)svg";

constexpr std::string_view values_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
  <rect width="1" height="1" fill="url(#paint) rgb(255 0 0 / 50%)" stroke="url(#none)" stroke-dasharray="1 2 3" stroke-linejoin="arcs" stroke-linecap="round" clip-path="url(#clip)" mask="url('#cover')" fill-rule="evenodd" stroke-miterlimit="10" font-weight="bold" font-style="italic" text-anchor="middle" stop-color="hsl(120, 100%, 25%)" filter="blur(2px)"/>
  <rect width="1" height="1" fill="bogus" stroke-width="-1" stroke-dasharray="0 0" opacity="2" font-weight="1001"/>
</svg>)svg";

}  // namespace

static UTest colours{"svg.color", [] {
                         "colours as CSS writes them"_test = [] {
                             expect(svg::parse_color("rebeccapurple") &&
                                    colour_is(*svg::parse_color("rebeccapurple"), 0x663399));
                             expect(svg::parse_color("Red") &&
                                    colour_is(*svg::parse_color("Red"), 0xff0000))
                                 << "names case aside";
                             expect(svg::parse_color("#0f0") &&
                                    colour_is(*svg::parse_color("#0f0"), 0x00ff00));
                             expect(svg::parse_color("rgb(255, 128, 0)") &&
                                    colour_is(*svg::parse_color("rgb(255, 128, 0)"), 0xff8000));
                             const auto percents = svg::parse_color("rgb(100%, 50%, 0%)");
                             expect(percents && close_to(percents->r, 1) &&
                                    close_to(percents->g, 0.5) && close_to(percents->b, 0));
                             const auto half = svg::parse_color("rgba(0, 0, 255, 0.5)");
                             expect(half && close_to(half->a, 0.5) && close_to(half->b, 1));
                             const auto green = svg::parse_color("hsl(120, 100%, 50%)");
                             expect(green && colour_is(*green, 0x00ff00));
                             const auto dark = svg::parse_color("hsla(240 100% 25% / 0.25)");
                             expect(dark && colour_is(*dark, 0x000080, 0.25f));
                             expect(svg::parse_color("transparent") &&
                                    svg::parse_color("transparent")->a == 0);
                             expect(!svg::parse_color("bogus") && !svg::parse_color("rgb(1,2)") &&
                                    !svg::parse_color("#12345"));
                         };
                     }};

static UTest cascading{
    "svg.cascade", [] {
        "presentation attributes, then style sheets by specificity and order, then the style attribute; !important above all"_test =
            [] {
                const auto document = svg::read(cascade_text);
                expect(document.has_value());
                if (!document)
                    return;
                const auto& plain = document->style(3);
                expect(plain.fill.kind == svg::Paint::Kind::color &&
                       colour_is(plain.fill.color, 0x0000ff))
                    << "a style sheet's `rect` over the presentation attribute";
                const auto& warm = document->style(4);
                expect(colour_is(warm.fill.color, 0xffa500) &&
                       warm.stroke.kind == svg::Paint::Kind::color &&
                       colour_is(warm.stroke.color, 0xff0000))
                    << "a class over a type";
                expect(close_to(warm.stroke_width, 3)) << "g > rect.warm";
                expect(close_to(warm.opacity, 0.5)) << "rect + rect";
                const auto& special = document->style(5);
                expect(colour_is(special.fill.color, 0x008080)) << "the style attribute over an id";
                const auto& loud = document->style(6);
                expect(colour_is(loud.stroke.color, 0x800080))
                    << "!important in a sheet over the style attribute";
                expect(colour_is(loud.fill.color, 0x000080)) << "!important in the style attribute";
                const auto& circle = document->style(7);
                expect(colour_is(circle.fill.color, 0xff0000) && close_to(circle.stroke_width, 2))
                    << "inherited from the group";
                std::size_t said = 0;
                for (const auto& problem : document->problems)
                    if (problem.message.contains("is not read"))
                        ++said;
                expect(eq(said, std::size_t{2})) << "@media and :hover, each said";
            };

        "inheritance and `inherit`; currentColor; font sizes and the lengths that follow them"_test =
            [] {
                const auto document = svg::read(inherit_text);
                expect(document.has_value());
                if (!document)
                    return;
                const auto& text = document->style(2);
                expect(close_to(text.font_size, 30) && close_to(text.stroke_width, 15))
                    << "1.5em of 20; 0.5em of its own 30";
                expect(text.stroke.kind == svg::Paint::Kind::color &&
                       colour_is(text.stroke.color, 0x808000))
                    << "currentColor from the root's colour";
                expect(close_to(text.opacity, 1)) << "opacity is not inherited";
                expect(!text.visible) << "visibility is";
                const auto& inner = document->style(3);
                expect(close_to(inner.opacity, 0.5)) << "unless asked";
                expect(close_to(inner.font_size, 10)) << "50% of 20";
                const auto& rect = document->style(4);
                expect(rect.visible) << "a child visible again";
                expect(colour_is(rect.fill.color, 0x123456)) << "currentColor after its own color";
                expect(close_to(document->length_of(4, "width", 'x'), 20) &&
                       close_to(document->length_of(4, "height", 'y'), 5))
                    << "2em and 1ex of 10";
                expect(document->style(5).display == false && document->style(6).display == false)
                    << "display: none, and what is inside it";
                expect(document->style(1).display);
            };

        "every property's values; values that are not valid, left out and said"_test = [] {
            const auto document = svg::read(values_text, "values.svg");
            expect(document.has_value());
            if (!document)
                return;
            const auto& style = document->style(1);
            expect(style.fill.kind == svg::Paint::Kind::server && style.fill.server == "paint" &&
                   style.fill.fallback && colour_is(style.fill.color, 0xff0000, 0.5f));
            expect(style.stroke.kind == svg::Paint::Kind::server && !style.stroke.fallback);
            expect(style.stroke_dasharray == std::vector<double>{1, 2, 3, 1, 2, 3})
                << "an odd list written twice";
            expect(style.stroke_linejoin == svg::LineJoin::arcs &&
                   style.stroke_linecap == svg::LineCap::round);
            expect(style.clip_path == "clip" && style.mask == "cover" &&
                   style.filter == "blur(2px)");
            expect(style.fill_rule == geom::FillRule::even_odd &&
                   close_to(style.stroke_miterlimit, 10));
            expect(style.font_weight == 700 && style.font_style == svg::Style::FontStyle::italic &&
                   style.text_anchor == svg::Style::Anchor::middle);
            expect(colour_is(style.stop_color, 0x008000));
            const auto& wrong = document->style(2);
            expect(colour_is(wrong.fill.color, 0x000000) && close_to(wrong.stroke_width, 1) &&
                   wrong.stroke_dasharray.empty() && close_to(wrong.opacity, 1) &&
                   wrong.font_weight == 400)
                << "each left as it would be without it (an opacity of 2 is clamped to 1)";
            // (Its paint servers, clip path and mask are not in it: those references are said
            // too, and counted by the references' test.)
            std::vector<std::string> said;
            for (const auto& problem : document->problems)
                if (!problem.message.contains("refers to"))
                    said.push_back(problem.text());
            for (const auto& line : said)
                std::println("  {}", line);
            expect(eq(said.size(), std::size_t{3})) << "fill, stroke-width and font-weight";
            expect(std::ranges::all_of(said, [](const std::string& line) {
                return line.starts_with("values.svg:3:3: <rect>:");
            }));
        };
    }};
