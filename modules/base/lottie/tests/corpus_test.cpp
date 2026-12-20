// mlibs.lottie against the community's files (tests/corpus, README there): the specification's
// examples and tests, and Skia's Skottie test animations. Each is read, written, read back to the
// same model and written again to the same text; the specification's are valid against its schema
// as read and as written, and its invalid ones are not.
import std;
import mlibs.lottie;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace lottie = mlibs::lottie;

namespace {

std::filesystem::path corpus() {
    return std::filesystem::path(std::source_location::current().file_name()).parent_path() /
           "corpus";
}

std::string contents(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::vector<std::filesystem::path> files(std::string_view part) {
    std::vector<std::filesystem::path> out;
    for (const auto& entry : std::filesystem::directory_iterator(corpus() / part))
        if (entry.path().extension() == ".json")
            out.push_back(entry.path());
    std::ranges::sort(out);
    return out;
}

std::string first(const std::vector<mlibs::json::Problem>& problems) {
    return problems.empty()
               ? std::string{}
               : std::format("{} ({} in all)", problems.front().text(), problems.size());
}

// Read, written, read back the same, written again the same; the number of files that did.
std::size_t round_trips(std::string_view part, bool valid) {
    std::size_t passed = 0;
    for (const auto& path : files(part)) {
        const auto name = path.filename().string();
        const auto text = contents(path);
        const auto animation = lottie::read(text, name);
        expect(animation.has_value())
            << std::format("{} reads: {}", name, animation ? "" : first(animation.error()));
        if (!animation)
            continue;
        const auto written = lottie::write(*animation);
        const auto again = lottie::read(written, name);
        expect(again && *again == *animation) << std::format("{} reads back the same", name);
        expect(again && lottie::write(*again) == written)
            << std::format("{} writes the same text again", name);
        if (valid) {
            const auto as_read = lottie::validate(text, name);
            expect(as_read.empty())
                << std::format("{} is valid against the schema: {}", name, first(as_read));
            const auto as_written = lottie::validate(written, name);
            expect(as_written.empty())
                << std::format("{} is valid as written: {}", name, first(as_written));
            // Three of the specification's own files use what it does not define: an expression,
            // and the unknown types a player is to skip.
            const std::map<std::string, std::vector<lottie::Beyond>> uses{
                {"test-gradient-fill.json", {{"/layers/0/ks/r", "expression"}}},
                {"test-unknown-layer.json", {{"/layers/0", "a layer of type 137"}}},
                {"test-unknown-shape.json", {{"/layers/0/shapes/0", "a shape of type \"unknown\""}}},
            };
            const auto found = lottie::beyond_specification(*animation);
            const auto expected = uses.contains(name) ? uses.at(name) : std::vector<lottie::Beyond>{};
            expect(found == expected) << std::format("{} uses {} beyond the specification, as expected", name, found.size());
        }
        if (again && *again == *animation)
            ++passed;
    }
    return passed;
}

}  // namespace

UTest
    specification_corpus{"the specification's examples and tests: read, written, read back, valid",
                         [] {
                             const auto count = files("spec").size();
                             expect(count == 24) << std::
                                     format("the corpus holds the specification's 24 files ({})",
                                            count);
                             expect(round_trips("spec", true) == count) << "each of them";
                         }};

UTest
    specification_invalid{"the specification's invalid files are refused by its schema", [] {
                              for (const auto& path : files("spec-invalid")) {
                                  const auto name = path.filename().string();
                                  const auto problems = lottie::validate(contents(path), name);
                                  expect(!problems.empty() && problems.front().file == name &&
                                         !problems.front().at.empty())
                                      << std::format("{} has a problem at a pointer of its own: {}",
                                                     name, first(problems));
                              }
                          }};

UTest skottie_corpus{"Skia's Skottie test animations: read, written and read back the same", [] {
                         const auto count = files("skottie").size();
                         expect(count == 51)
                             << std::format("the corpus holds 51 of Skottie's files ({})", count);
                         expect(round_trips("skottie", false) == count) << "each of them";
                     }};
