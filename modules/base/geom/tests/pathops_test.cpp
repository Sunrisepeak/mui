// mlibs.geom.outline beside Skia's PathOps (tests/data/pathops.json, written by
// tests/bench/competitors/js/pathops.mjs): the same outlines combined the same ways, each result's
// area held to a reference. The reference is the outlines flattened to 1e-5 and combined on a grid
// of 1e-7 (its error is below the perimeter times 1e-5); both results are measured with the same
// flattening.
import std;
import mlibs.geom;
import mlibs.geom.outline;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace geom = mlibs::geom;

namespace {

std::filesystem::path data() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path() /
           "data";
}

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

constexpr float fine = 1e-5f;

}  // namespace

UTest pathops{"beside Skia's PathOps: the same cases, the areas against a fine reference", [] {
                  const auto text = contents(data() / "pathops.json");
                  const auto document = mlibs::json::Document::parse(text, "pathops.json");
                  expect(document.has_value()) << (document ? "" : document.error().text());
                  if (!document)
                      return;
                  const std::map<std::string, geom::Combine2D, std::less<>>
                      ways{{"unite", geom::Combine2D::unite},
                           {"subtract", geom::Combine2D::subtract},
                           {"intersect", geom::Combine2D::intersect},
                           {"exclude", geom::Combine2D::exclude}};
                  double ours_worst = 0, theirs_worst = 0;
                  std::size_t cases = 0, ours_closer = 0, theirs_closer = 0;
                  for (const auto& item : document->root()["cases"].items()) {
                      const auto name = item["name"].text().value_or(""),
                                 op = item["op"].text().value_or("");
                      const auto rule = item["rule"].text() == "evenodd" ? geom::FillRule::even_odd
                                                                         : geom::FillRule::nonzero;
                      const auto first = geom::parse_path_data(item["first"].text().value_or(""));
                      const auto second = geom::parse_path_data(item["second"].text().value_or(""));
                      const auto result_text = item["result"].text().value_or("");
                      // PathOps writes nothing for an empty result.
                      const auto theirs =
                          result_text.empty()
                              ? std::expected<geom::PathData, geom::PathDataError>{geom::PathData{}}
                              : geom::parse_path_data(result_text);
                      expect(first && second && theirs && ways.contains(op))
                          << std::format("{} {} {}: the case reads", name, op,
                                         item["rule"].text().value_or(""));
                      if (!first || !second || !theirs || !ways.contains(op))
                          continue;
                      const auto how = ways.find(op)->second;
                      const auto reference = geom::combine(first->view(), second->view(), how, rule,
                                                           {.tolerance = fine, .grid = 1e-7});
                      const auto ours =
                          geom::combine_curves(first->view(), second->view(), how, rule);
                      expect(reference && ours) << std::format("{} {}: combined", name, op);
                      if (!reference || !ours)
                          continue;
                      const double truth = geom::enclosed_area(reference->path.view(),
                                                               geom::FillRule::nonzero, fine);
                      const double our_area =
                          geom::enclosed_area(ours->path.view(), geom::FillRule::nonzero, fine);
                      // PathOps says how its result is filled (even-odd, every case here).
                      const auto their_rule = item["result_rule"].text() == "evenodd"
                                                  ? geom::FillRule::even_odd
                                                  : geom::FillRule::nonzero;
                      const double their_area =
                          geom::enclosed_area(theirs->view(), their_rule, fine);
                      const double scale = std::max(truth, 1.0);
                      const double our_error = std::abs(our_area - truth) / scale,
                                   their_error = std::abs(their_area - truth) / scale;
                      ours_worst = std::max(ours_worst, our_error);
                      theirs_worst = std::max(theirs_worst, their_error);
                      if (their_error > 1e-4 || our_error > 1e-4)
                          std::println("  {} {} {}: ours {:.3e}, PathOps {:.3e} from the reference",
                                       name, op, item["rule"].text().value_or(""), our_error,
                                       their_error);
                      if (our_error < their_error)
                          ++ours_closer;
                      if (their_error < our_error)
                          ++theirs_closer;
                      // At par with PathOps at worst: within a millionth of the area of its error.
                      expect(our_error <= their_error + 1e-6)
                          << std::format("{} {} {}: ours {:.3e} from the reference, PathOps {:.3e} "
                                         "(areas {}, {}, {}; {} of {} pieces untraced)",
                                         name, op, item["rule"].text().value_or(""), our_error,
                                         their_error, our_area, their_area, truth,
                                         std::ranges::count(ours->pieces, false,
                                                            &geom::Piece::traced),
                                         ours->pieces.size());
                      ++cases;
                  }
                  expect(cases == 64) << std::format("64 cases ({})", cases);
                  std::println("  {} cases: the worst relative area error ours {:.3e}, PathOps "
                               "{:.3e}; ours closer in {}, PathOps in {}",
                               cases, ours_worst, theirs_worst, ours_closer, theirs_closer);
              }};

UTest outline_degenerate{"degenerate outlines: empty, flat, a point, the same twice, touching", [] {
                             const geom::PathData empty;
                             geom::PathData square;
                             square.verbs = {geom::PathVerb::move, geom::PathVerb::line,
                                             geom::PathVerb::line, geom::PathVerb::line,
                                             geom::PathVerb::close};
                             square.points = {{0, 0}, {4, 0}, {4, 4}, {0, 4}};
                             geom::PathData flat;  // a contour of no area: a line there and back
                             flat.verbs = {geom::PathVerb::move, geom::PathVerb::line,
                                           geom::PathVerb::line, geom::PathVerb::close};
                             flat.points = {{1, 1}, {3, 3}, {1, 1}};
                             geom::PathData dot;
                             dot.verbs = {geom::PathVerb::move, geom::PathVerb::close};
                             dot.points = {{2, 2}};
                             const auto area_of =
                                 [](const std::expected<geom::Restored, std::string>& result) {
                                     return result ? geom::enclosed_area(result->path.view())
                                                   : -1.0;
                                 };
                             for (const geom::PathData* other :
                                  std::array<const geom::PathData*, 3>{&empty, &flat, &dot}) {
                                 expect(area_of(geom::combine_curves(square.view(), other->view(),
                                                                     geom::Combine2D::unite)) == 16)
                                     << "with nothing: itself";
                                 expect(area_of(geom::combine_curves(square.view(), other->view(),
                                                                     geom::Combine2D::subtract)) ==
                                        16)
                                     << "less nothing: itself";
                                 expect(area_of(geom::combine_curves(square.view(), other->view(),
                                                                     geom::Combine2D::intersect)) ==
                                        0)
                                     << "and nothing: nothing";
                             }
                             const auto both_empty =
                                 geom::combine_curves(empty.view(), empty.view(),
                                                      geom::Combine2D::unite);
                             expect(both_empty && both_empty->path.verbs.empty() &&
                                    both_empty->pieces.empty())
                                 << "nothing with nothing: no contour";
                             expect(area_of(geom::combine_curves(square.view(), square.view(),
                                                                 geom::Combine2D::subtract)) == 0)
                                 << "itself less itself";
                             expect(area_of(geom::combine_curves(square.view(), square.view(),
                                                                 geom::Combine2D::exclude)) == 0)
                                 << "itself or itself, not both";
                             expect(area_of(geom::combine_curves(square.view(), square.view(),
                                                                 geom::Combine2D::intersect)) == 16)
                                 << "itself and itself";
                             geom::PathData corner;  // touching at one point
                             corner.verbs = square.verbs;
                             corner.points = {{4, 4}, {8, 4}, {8, 8}, {4, 8}};
                             expect(area_of(geom::combine_curves(square.view(), corner.view(),
                                                                 geom::Combine2D::unite)) == 32)
                                 << "touching at a corner";
                             expect(area_of(geom::combine_curves(square.view(), corner.view(),
                                                                 geom::Combine2D::intersect)) == 0)
                                 << "they share no area";
                             // Reversed: a contour drawn the other way is the same outline under
                             // both rules.
                             geom::PathData reversed;
                             reversed.verbs = square.verbs;
                             reversed.points = {{0, 0}, {0, 4}, {4, 4}, {4, 0}};
                             expect(area_of(geom::combine_curves(reversed.view(), corner.view(),
                                                                 geom::Combine2D::unite)) == 32)
                                 << "the other way round";
                         }};
