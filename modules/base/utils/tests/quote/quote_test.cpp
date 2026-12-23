// mlibs.quote: a JSON string that reads back, and markup with the marks asked for.
import std;
import mlibs.quote;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace quote = mlibs::quote;

static UTest cases{"mlibs.quote", [] {
    "a JSON string: quotes, backslashes and control characters escaped, UTF-8 as it is"_test = [] {
        expect(eq(quote::json("a\"b\\c\n\t\r\b\f"), std::string(R"("a\"b\\c\n\t\r\b\f")")));
        expect(eq(quote::json(std::string_view("\x01\x1f", 2)), std::string(R"("\u0001\u001f")")));
        expect(eq(quote::json("é 中"), std::string("\"é 中\"")));
    };
    "markup: & < > always, the quote marks as asked"_test = [] {
        expect(eq(quote::xml("<a href=\"x\">&'", quote::Marks::text), std::string("&lt;a href=\"x\"&gt;&amp;'")));
        expect(eq(quote::xml("<\"'>"), std::string("&lt;&quot;'&gt;")));
        expect(eq(quote::xml("<\"'>", quote::Marks::either), std::string("&lt;&quot;&apos;&gt;")));
        std::string page = "<p>";
        quote::xml(page, "a & b", quote::Marks::text);
        expect(eq(page, std::string("<p>a &amp; b")) && quote::xml("") == "" && quote::xml("plain") == "plain");
    };
}};
