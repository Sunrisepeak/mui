// The book of where participants are (D-419): one entry a participant whatever session they come by, each part with
// when it changed, the revision raised by changes alone, and a participant gone with all of theirs.
import std;
import meng.agent;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;

static UTest cases{"meng.agent.presence", [] {
    "a participant's sessions are one entry; the same again changes nothing"_test = [] {
        agent::Presence book;
        const agent::Pointed place{.target = {"document", "promo/0/1"}, .place = {{12, 4}, 2}, .time = 1.5, .doing = "drag"};
        book.point("agent:ada;via=service:session-1", place, 10);
        const auto after = book.revision();
        book.point("agent:ada;via=person:alice", place, 11);
        expect(eq(book.revision(), after)) << "nothing moved";
        expect(fatal(eq(book.all().size(), std::size_t{1})));
        const agent::Participant* ada = book.of("agent:ada");
        expect(fatal(ada != nullptr));
        expect(ada->actor == "agent:ada" && ada->pointer == place && ada->pointed == 10);
        expect(ada->pointer->place.values().size() == 2);
    };

    "pointer, focus and selection move on their own; leaving takes all of them"_test = [] {
        agent::Presence book;
        book.point("person:alice", agent::Pointed{.target = {"ui", "main/list"}}, 1);
        book.focus("person:alice", agent::Target{"ui", "main/search"}, 2);
        book.select("person:alice", {{"document", "a"}, {"document", "b"}}, 3);
        book.select("agent:bo", {{"world", "crate"}}, 4);
        const agent::Participant* alice = book.of("person:alice");
        expect(fatal(alice != nullptr));
        expect(alice->pointed == 1 && alice->focused == 2 && alice->selected == 3 && alice->selection.size() == 2);
        expect(fatal(eq(book.all().size(), std::size_t{2})));
        expect(book.all()[0].actor == "person:alice" && book.all()[1].actor == "agent:bo") << "in the order they came";
        const auto before = book.revision();
        book.leave("person:alice;via=service:session-9");
        expect(book.revision() > before && book.of("person:alice") == nullptr && book.all().size() == 1);
        book.leave("person:alice");
        expect(eq(book.revision(), before + 1)) << "gone once";
    };
}};
