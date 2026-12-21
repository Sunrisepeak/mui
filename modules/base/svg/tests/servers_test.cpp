// mlibs.svg's references: gradients through their href chains (attributes and stops), patterns,
// clip paths and masks with their units and defaults, <use> of an element and of a symbol fitted
// into its viewport, images and their data URLs, exact bounding boxes; references that lead
// nowhere, each said.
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

constexpr std::string_view servers_text =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="200" height="100">
  <defs>
    <linearGradient id="base" x2="0.5" spreadMethod="reflect">
      <stop offset="0" stop-color="red"/>
      <stop offset="150%" style="stop-color: blue; stop-opacity: 0.5"/>
      <stop offset="0.25" stop-color="lime"/>
    </linearGradient>
    <linearGradient id="derived" xlink:href="#base" y2="1" gradientTransform="rotate(90)"/>
    <radialGradient id="round" xlink:href="#base" cx="0.3" gradientUnits="userSpaceOnUse" r="10%"/>
    <pattern id="tiles" width="10" height="10" patternUnits="userSpaceOnUse" viewBox="0 0 5 5">
      <rect width="5" height="5"/>
    </pattern>
    <pattern id="moved" href="#tiles" x="3"/>
    <clipPath id="clip" clipPathUnits="objectBoundingBox" transform="scale(2)">
      <rect width="0.5" height="0.5"/>
      <g/>
      <circle r="0.1"/>
    </clipPath>
    <mask id="cover" mask-type="alpha" maskContentUnits="objectBoundingBox"/>
    <mask id="plain" maskUnits="userSpaceOnUse"/>
    <symbol id="icon" viewBox="0 0 10 10"><rect width="10" height="10"/></symbol>
    <rect id="box" width="4" height="4"/>
  </defs>
  <use id="placed" href="#box" x="5" y="6"/>
  <use id="fitted" href="#icon" x="1" width="20" height="40"/>
  <g id="loop"><use href="#loop"/></g>
  <use href="#nowhere"/>
  <image x="1" y="2" width="3" height="4" preserveAspectRatio="xMinYMax slice" href="data:image/png;base64,iVBO Rw0K"/>
  <image href="photo.jpg"/>
  <path id="curve" d="M0 0 C 10 -10 20 10 30 0"/>
  <circle id="ring" cx="10" cy="10" r="5"/>
  <rect fill="url(#missing) green" clip-path="url(#box)" width="1" height="1"/>
  <linearGradient id="odd" href="#box"/>
</svg>)svg";

}  // namespace

static UTest references{
    "svg.references", [] {
        "a gradient through its href chain: attributes and stops; offsets in order; userSpaceOnUse"_test =
            [] {
                const auto document = svg::read(servers_text);
                expect(document.has_value());
                if (!document)
                    return;
                const auto base = document->gradient("base");
                expect(base && !base->radial && close_to(base->x2, 0.5) &&
                       base->spread == svg::Gradient::Spread::reflect);
                expect(base && base->stops.size() == 3);
                if (base && base->stops.size() == 3) {
                    expect(close_to(base->stops[1].offset, 1) && close_to(base->stops[2].offset, 1))
                        << "150% clamped to 1; 0.25 raised to the one before";
                    expect(close_to(base->stops[1].color.b, 1) &&
                           close_to(base->stops[1].opacity, 0.5));
                }
                const auto derived = document->gradient("derived");
                expect(derived && close_to(derived->x2, 0.5) && close_to(derived->y2, 1) &&
                       derived->stops.size() == 3 &&
                       derived->spread == svg::Gradient::Spread::reflect)
                    << "x2, spread and stops from #base; y2 its own";
                expect(derived && close_to(derived->transform.b, 1, 1e-12));
                const auto round = document->gradient("round");
                expect(round && round->radial && round->units == svg::Units::user_space_on_use);
                expect(round && close_to(round->cx, 0.3) && close_to(round->fx, 0.3)) << "fx is cx";
                expect(round &&
                       close_to(round->r, 0.1 * std::sqrt((200.0 * 200 + 100.0 * 100) / 2)))
                    << "10% of the viewport's normalised diagonal";
                expect(round && close_to(round->cy, 50)) << "a default of 50% in user space";
                expect(round && round->stops.size() == 3) << "stops across kinds";
                expect(!document->gradient("tiles") && !document->gradient("none"));
            };

        "patterns, clip paths and masks with their units and defaults"_test = [] {
            const auto document = svg::read(servers_text);
            expect(document.has_value());
            if (!document)
                return;
            const auto tiles = document->pattern("tiles");
            expect(tiles && tiles->units == svg::Units::user_space_on_use &&
                   close_to(tiles->width, 10) && tiles->view_box &&
                   close_to(tiles->view_box->width, 5) && tiles->content == tiles->element);
            const auto moved = document->pattern("moved");
            expect(moved && close_to(moved->x, 3) && close_to(moved->width, 10) &&
                   moved->content == tiles->element)
                << "its tile and size from #tiles";
            const auto clip = document->clip("clip");
            expect(clip && clip->units == svg::Units::object_bounding_box &&
                   close_to(clip->transform.a, 2) && clip->shapes.size() == 2)
                << "the shapes, not the group";
            const auto cover = document->mask("cover");
            expect(cover && !cover->luminance && cover->units == svg::Units::object_bounding_box &&
                   cover->content_units == svg::Units::object_bounding_box &&
                   close_to(cover->x, -0.1) && close_to(cover->width, 1.2));
            const auto plain = document->mask("plain");
            expect(plain && plain->luminance && close_to(plain->x, -20) &&
                   close_to(plain->height, 120))
                << "-10% and 120% of the viewport";
        };

        "<use> of an element and of a symbol fitted; images and data URLs; exact bounding boxes"_test =
            [] {
                const auto document = svg::read(servers_text);
                expect(document.has_value());
                if (!document)
                    return;
                const auto placed = document->use(document->find("placed"));
                expect(placed && placed->target == document->find("box") &&
                       close_to(placed->transform.e, 5) && close_to(placed->transform.f, 6));
                const auto fitted = document->use(document->find("fitted"));
                // 10 × 10 into 20 × 40, meeting: scale 2, centred along y (10 spare each side).
                expect(fitted && close_to(fitted->transform.a, 2) &&
                       close_to(fitted->transform.e, 1) && close_to(fitted->transform.f, 10));
                const std::size_t loop = document->find("loop");
                expect(!document->use(document->elements[loop].children.front()))
                    << "a use inside what it uses";
                std::size_t images = 0;
                for (std::size_t at = 0; at < document->elements.size(); ++at)
                    if (const auto image = document->image(at)) {
                        if (images++ == 0) {
                            expect(image->media_type == "image/png" &&
                                   image->data ==
                                       std::vector<std::uint8_t>{0x89, 'P', 'N', 'G', '\r', '\n'})
                                << "base64 across a space";
                            expect(close_to(image->x, 1) && close_to(image->height, 4) &&
                                   image->aspect_ratio.slice &&
                                   image->aspect_ratio.align ==
                                       svg::AspectRatio::Align::x_min_y_max);
                        } else {
                            expect(image->href == "photo.jpg" && image->data.empty());
                        }
                    }
                expect(eq(images, std::size_t{2}));
                const auto curve = document->bounding_box(document->find("curve"));
                // x(t) = 30t; y(t) = 30·t·(1−t)·(2t − 1), whose extrema at t = 1/2 ± √3/6 are
                // ∓√3·5/3 = ∓2.886751, inside its control points' ±10.
                expect(curve && close_to(curve->x, 0) && close_to(curve->width, 30, 1e-4) &&
                       close_to(curve->y, -2.8867513, 1e-4) &&
                       close_to(curve->height, 2 * 2.8867513, 1e-4))
                    << (curve ? std::format("{} {} {} {}", curve->x, curve->y, curve->width,
                                            curve->height)
                              : std::string("none"));
                const auto ring = document->bounding_box(document->find("ring"));
                expect(ring && close_to(ring->x, 5, 1e-5) && close_to(ring->width, 10, 1e-5))
                    << "the circle, not its control points";
            };

        "references that lead nowhere, each said"_test = [] {
            const auto document = svg::read(servers_text, "refs.svg");
            expect(document.has_value());
            if (!document)
                return;
            std::vector<std::string> said;
            for (const auto& problem : document->problems)
                said.push_back(problem.text());
            for (const auto& line : said)
                std::println("  {}", line);
            const auto has = [&](std::string_view part) {
                return std::ranges::any_of(said, [&](const std::string& line) {
                    return line.contains(part);
                });
            };
            expect(has("fill refers to #missing, which is not there: its fallback colour is used"));
            expect(has("clip-path refers to #box, which is not a <clipPath>"));
            expect(has("href=\"#loop\" refers to itself or an ancestor"));
            expect(has("href=\"#nowhere\" refers to nothing here"));
            expect(has("<linearGradient>: href=\"#box\" refers to no gradient"));
            expect(eq(said.size(), std::size_t{5}));
        };
    }};
