// mlibs.blank: a text's ends without its blanks, and nothing else.
import std;
import mlibs.blank;

namespace {
int failures = 0;
void check(bool ok, std::string_view what) {
    if (!ok) {
        ++failures;
        std::println("  FAIL  {}", what);
    }
}
}  // namespace

int main() {
    using mlibs::blank::trimmed;
    check(trimmed(" \t\r\n a b \n\r\t ") == "a b", "both ends, what is inside left");
    check(trimmed("ab") == "ab" && trimmed("") == "", "nothing to take");
    check(trimmed(" \t\n\r").empty(), "all blank");
    check(trimmed("\fa\f") == "\fa\f", "a form feed is not one of them");
    constexpr std::string_view text = "  x ";
    static_assert(trimmed(text).data() == text.data() + 2);
    std::println("mlibs.blank: {} failure(s)", failures);
    return failures ? 1 : 0;
}
