// mlibs.utf8: each length at its ends, and what is no character written as U+FFFD.
import std;
import mlibs.utf8;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;

static UTest cases{"mlibs.utf8", [] {
    const auto written = [](char32_t code) {
        std::string out;
        mlibs::utf8::append(out, code);
        return out;
    };
    "one to four bytes, at each length's ends"_test = [written] {
        expect(written(0) == std::string("\0", 1) && written(0x7F) == "\x7F");
        expect(written(0x80) == "\xC2\x80" && written(0x7FF) == "\xDF\xBF");
        expect(written(0x800) == "\xE0\xA0\x80" && written(0xFFFF) == "\xEF\xBF\xBF");
        expect(written(0x10000) == "\xF0\x90\x80\x80" && written(0x10FFFF) == "\xF4\x8F\xBF\xBF");
    };
    "a surrogate or a value past the last is U+FFFD"_test = [written] {
        const std::string replaced = "\xEF\xBF\xBD";
        expect(written(0xD800) == replaced && written(0xDFFF) == replaced && written(0x110000) == replaced);
    };
    "appended after what is there"_test = [] {
        std::string out = "a";
        mlibs::utf8::append(out, U'é');
        expect(eq(out, std::string("a\xC3\xA9")));
    };
}};
