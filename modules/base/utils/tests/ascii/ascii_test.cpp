// mlibs.ascii: the classes of characters as the C locale has them, lower case that leaves UTF-8 whole, trimming and
// hex digits.
import std;
import mlibs.ascii;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace ascii = mlibs::ascii;

static UTest cases{"mlibs.ascii", [] {
    "every byte is what the C locale says of it"_test = [] {
        for (int value = 0; value < 256; ++value) {
            const char c = static_cast<char>(value);
            expect(ascii::space(c) == (std::isspace(value) != 0) && ascii::digit(c) == (std::isdigit(value) != 0) &&
                   ascii::letter(c) == (std::isalpha(value) != 0) && ascii::lower(c) == static_cast<char>(std::tolower(value)))
                << value;
        }
    };
    "lower case and comparing without case leave the bytes above 127"_test = [] {
        expect(eq(ascii::lower("Content-TYPE: É"), std::string("content-type: É")));
        expect(ascii::equal_ignoring_case("Keep-Alive", "keep-alive") && !ascii::equal_ignoring_case("keep", "keep-alive") &&
               ascii::equal_ignoring_case("", ""));
    };
    "trimmed of the blank characters, or of those named"_test = [] {
        expect(eq(ascii::trimmed(" \t a b \r\n"), std::string_view("a b")));
        expect(eq(ascii::trimmed(" \n x \n ", " \t"), std::string_view("\n x \n")));
        expect(eq(ascii::trimmed(", a ,", " ,"), std::string_view("a")));
        const std::string_view blank = "   ";
        expect(ascii::trimmed(blank).empty() && ascii::trimmed("").empty());
    };
    "hex digits"_test = [] {
        expect(ascii::hex_value('0') == 0 && ascii::hex_value('9') == 9 && ascii::hex_value('a') == 10 && ascii::hex_value('F') == 15);
        expect(ascii::hex_value('g') == -1 && ascii::hex_value(' ') == -1 && ascii::hex_value('\x80') == -1);
    };
}};
