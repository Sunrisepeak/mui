// mlibs.svg's text as data: characters after SVG's white-space handling (collapsed by default,
// kept with xml:space="preserve"), the spans each element holds with its style, position lists
// assigned per character (a descendant's over its ancestor's, rotate's last value repeated),
// textPath's path and offset, textLength; nothing shaped.
import std;
import mcpplibs.mtest;
import mlibs.svg;

using namespace mcpplibs::mtest;
namespace svg = mlibs::svg;

namespace {

constexpr std::string_view text_document =
    R"svg(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="200" height="100">
  <path id="curve" d="M0 50 L200 50"/>
  <text id="plain" x="10 20 30" y="40" dx="1" rotate="5 10" textLength="100" lengthAdjust="spacingAndGlyphs" fill="red">
    Hello,   <tspan id="inner" x="50" dy="2 3" fill="blue" rotate="-1">big</tspan>
    world!
  </text>
  <text id="kept" xml:space="preserve">  two  spaces	tab
line</text>
  <text id="along"><textPath xlink:href="#curve" startOffset="25%">on a path</textPath> after</text>
  <text id="unicode">Ünïcödé 文字</text>
  <text id="hidden">shown <tspan display="none">not shown</tspan>end</text>
</svg>)svg";

std::u32string u32(std::string_view ascii) {
    return {ascii.begin(), ascii.end()};
}

}  // namespace

static UTest
    texts{"svg.text", [] {
              "characters after white space; spans and their styles; positions per character"_test =
                  [] {
                      const auto document = svg::read(text_document);
                      expect(document.has_value());
                      if (!document)
                          return;
                      const auto text = document->text(document->find("plain"));
                      expect(text.has_value());
                      if (!text)
                          return;
                      expect(text->characters == u32("Hello, big world!"))
                          << "newlines gone, spaces collapsed, ends trimmed";
                      expect(eq(text->spans.size(), std::size_t{3}));
                      if (text->spans.size() == 3) {
                          const std::size_t inner = document->find("inner");
                          expect(text->spans[1].element == inner && text->spans[1].first == 7 &&
                                 text->spans[1].count == 3);
                          expect(document->style(text->spans[0].element).fill.color.r == 1 &&
                                 document->style(text->spans[1].element).fill.color.b == 1)
                              << "each span's style its element's";
                      }
                      expect(text->x[0] == 10.0 && text->x[1] == 20.0 && text->x[2] == 30.0 &&
                             !text->x[3].has_value());
                      expect(text->x[7] == 50.0) << "the tspan's own x for its first character";
                      expect(text->y[0] == 40.0 && !text->y[1].has_value());
                      expect(text->dx[0] == 1 && text->dx[1] == 0);
                      expect(text->dy[7] == 2 && text->dy[8] == 3 && text->dy[9] == 0);
                      expect(text->rotate[0] == 5 && text->rotate[1] == 10 &&
                             text->rotate[6] == 10 && text->rotate[7] == -1 &&
                             text->rotate[9] == -1 && text->rotate[11] == 10)
                          << "the last angle repeated; the tspan's over its own characters only";
                      expect(text->text_length == 100.0 && text->spacing_and_glyphs);
                  };

              "xml:space preserve; a textPath's path and offset; Unicode; display: none"_test = [] {
                  const auto document = svg::read(text_document);
                  expect(document.has_value());
                  if (!document)
                      return;
                  const auto kept = document->text(document->find("kept"));
                  expect(kept && kept->characters == u32("  two  spaces tab line"))
                      << "tabs and newlines as spaces, nothing collapsed";
                  const auto along = document->text(document->find("along"));
                  expect(along && along->characters == u32("on a path after") &&
                         along->spans.size() == 2);
                  if (along && along->spans.size() == 2) {
                      expect(along->spans[0].path == document->find("curve") &&
                             along->spans[0].start_offset.unit == svg::Length::Unit::percent &&
                             along->spans[0].start_offset.value == 25);
                      expect(along->spans[1].path == svg::none) << "after the textPath: no path";
                  }
                  const auto unicode = document->text(document->find("unicode"));
                  expect(unicode && unicode->characters == std::u32string(U"Ünïcödé 文字"));
                  const auto hidden = document->text(document->find("hidden"));
                  expect(hidden && hidden->characters == u32("shown end"));
                  expect(!document->text(document->find("curve"))) << "a path is no text";
              };
          }};
