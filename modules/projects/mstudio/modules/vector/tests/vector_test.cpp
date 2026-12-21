// mstudio.vector (ED9), as an agent asks it: shapes and a pen's path made, a path's anchors read, an anchor put on a
// curve and made a corner, a handle turned, two squares united and subtracted (the area each leaves), a circle united
// with a square keeping its curves, an offset; every refusal with what to give; and the agent contract on the subject.
import std;
import mcpplibs.mtest;
import mlibs.json;
import mstudio.vector;
import meng.agent.cts;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

namespace {

struct Answered {
    std::optional<mlibs::json::Document> data;
    std::string                          error;
    [[nodiscard]] mlibs::json::Node operator[](std::string_view key) const { return data->root()["data"][key]; }
};

Answered ask(agent::SubjectSession& session, const std::string& line) {
    Answered out;
    session.request(line, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        expect(fatal(parsed.has_value())) << record;
        const auto kind = parsed->root()["kind"].text();
        if (kind == "error") out.error = parsed->root()["code"].text().value_or("") + ": " + parsed->root()["text"].text().value_or("");
        if (kind == "data" && !out.data) out.data.emplace(std::move(*parsed));
    });
    return out;
}
std::string d_of(const Answered& answered) { return answered.data ? answered["d"].text().value_or("") : answered.error; }

}  // namespace

UTest cases{"mstudio.vector", [] {
    "shapes and a pen's path, as path data"_test = [] {
        mstudio::vector::Paths paths;
        agent::SubjectSession session({&paths});
        expect(eq(d_of(ask(session, R"({"op":"vector.shape","shape":"rectangle","at":[0,0],"size":[20,10]})")), std::string("M0 0 L20 0 L20 10 L0 10 Z")));
        const Answered star = ask(session, R"({"op":"vector.shape","shape":"star","at":[50,50],"radius":40,"inner":16,"points":5})");
        expect(star.data.has_value() && star["anchors"].integer() == 10) << star.error;
        const Answered pen = ask(session, R"({"op":"vector.pen","points":[{"at":[0,0]},{"at":[40,0],"out":[60,20]},{"at":[40,40]}],"closed":true})");
        expect(pen.data.has_value() && d_of(pen).starts_with("M0 0 C") && d_of(pen).ends_with("Z")) << d_of(pen);
        const Answered none = ask(session, R"({"op":"vector.shape","shape":"blob","at":[0,0]})");
        expect(none.error.contains("rectangle, ellipse, polygon or star")) << none.error;
    };

    "anchors read, one put on a curve and made a corner, a handle turned"_test = [] {
        mstudio::vector::Paths paths;
        agent::SubjectSession session({&paths});
        const Answered read = ask(session, R"({"op":"vector.anchors","d":"M0 0 C10 0 20 10 20 20"})");
        expect(fatal(read.data.has_value())) << read.error;
        expect(read["anchors"].size() == 2 && read["segments"].integer() == 1 && read["anchors"][0]["out"].dump() == "[10.0,0.0]") << read.data->root().dump();
        const Answered split = ask(session, R"({"op":"vector.insert","d":"M0 0 C10 0 20 10 20 20","segment":0,"t":0.5})");
        expect(eq(d_of(split), std::string("M0 0 C5 0 10 2.5 13.75 6.25 C17.5 10 20 15 20 20")));
        const Answered corner = ask(session, std::format(R"({{"op":"vector.kind","d":"{}","anchor":1,"kind":"corner"}})", d_of(split)));
        expect(eq(d_of(corner), std::string("M0 0 C5 0 13.75 6.25 13.75 6.25 C13.75 6.25 20 15 20 20"))) << "its handles taken in: " << d_of(corner);
        const Answered turned = ask(session, std::format(R"({{"op":"vector.handle","d":"{}","anchor":1,"side":"out","to":[20,6.25],"mirror":"angle_and_length"}})", d_of(split)));
        const Answered turned_anchors = ask(session, std::format(R"({{"op":"vector.anchors","d":"{}"}})", d_of(turned)));
        expect(turned_anchors.data.has_value() && turned_anchors["anchors"][1]["kind"].text() == "symmetric") << d_of(turned);
        const Answered far = ask(session, R"({"op":"vector.remove","d":"M0 0 L10 0 L10 10","anchor":7})");
        expect(far.error.contains("no anchor 7")) << far.error;
        const Answered bad = ask(session, R"({"op":"vector.anchors","d":"M0 0 L10"})");
        expect(bad.error.contains("stops being path data")) << bad.error;
    };

    "two squares united and subtracted; a circle and a square united keep the circle's curves; an offset"_test = [] {
        mstudio::vector::Paths paths;
        agent::SubjectSession session({&paths});
        const std::string first = "M0 0 L20 0 L20 20 L0 20 Z", second = "M10 10 L30 10 L30 30 L10 30 Z";
        const Answered united = ask(session, std::format(R"({{"op":"vector.combine","d":"{}","with":"{}","how":"unite"}})", first, second));
        expect(united.data.has_value() && united["anchors"].integer() == 8) << d_of(united);
        const Answered cut = ask(session, std::format(R"({{"op":"vector.combine","d":"{}","with":"{}","how":"subtract"}})", first, second));
        expect(cut.data.has_value() && cut["anchors"].integer() == 6) << "an L of six corners: " << d_of(cut);
        const Answered round = ask(session, R"({"op":"vector.shape","shape":"ellipse","at":[30,15],"size":[10,10]})");
        const Answered both = ask(session, std::format(R"({{"op":"vector.combine","d":"{}","with":"{}","how":"unite"}})", first, d_of(round)));
        expect(both.data.has_value() && d_of(both).contains("C")) << "the circle's arcs are curves still: " << d_of(both);
        const Answered grown = ask(session, std::format(R"({{"op":"vector.offset","d":"{}","distance":4,"join":"miter"}})", first));
        const Answered grown_anchors = ask(session, std::format(R"({{"op":"vector.anchors","d":"{}"}})", d_of(grown)));
        expect(grown_anchors.data.has_value() && grown_anchors["anchors"].size() == 4) << d_of(grown);
        bool corner_out = false;
        for (const auto& anchor : grown_anchors["anchors"].items())
            if (anchor["at"].dump() == "[-4.0,-4.0]") corner_out = true;
        expect(corner_out) << "a mitred corner four out: " << d_of(grown);
        const Answered moved = ask(session, R"({"op":"vector.transform","d":"M0 0 L10 0 L10 10 Z","by":[5,5],"turn":90,"about":[5,5]})");
        expect(eq(d_of(moved), std::string("M15 5 L15 15 L5 15 Z"))) << "turned a quarter about (5, 5), then moved: " << d_of(moved);
        const Answered how = ask(session, std::format(R"({{"op":"vector.combine","d":"{}","with":"{}","how":"merge"}})", first, second));
        expect(how.error.contains("unite, subtract, intersect or exclude")) << how.error;
    };

    // The agent contract: a subject of pure operations has no state to observe or change.
    meng::agent::cts::declare({.make = [] { return std::make_unique<mstudio::vector::Paths>(); }, .read = R"({"op":"vector.anchors","d":"M0 0 L10 0"})"},
                              {.subject = "mstudio.vector"});
}};
