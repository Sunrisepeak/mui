// Reviews in the agent kernel (D-482..D-484): a mark is an annotation of a review. While the review is made it holds
// nothing and others are told only that it is under way (V3); handed over, each mark comes whole with what happened at
// its place since the version (V3, V4), follows its node (V7), is held where it is to be kept or once taken, and a write
// names it (`mark`) to be recorded on it. Answers are no slower for a review (V2).
import std;
import openas;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace control = meng::agent::control;

namespace {

// A board of named cells, designed: `board.set` writes one, `board.move` renames it, `board.remove` takes it out.
class Board final : public agent::DesignSubject {
public:
    std::string_view name() const noexcept override { return "board"; }
    std::string_view interface_name() const noexcept override { return "example.board@1"; }
    agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    std::span<const control::CatalogEntry> operations() const noexcept override {
        static constexpr std::array<control::Parameter, 2> set{{{"at", "string", "the cell", false}, {"value", "string", "its text", true}}};
        static constexpr std::array<control::Parameter, 2> move{{{"at", "string", "the cell", false}, {"to", "string", "its new name", false}}};
        static constexpr std::array<control::Parameter, 1> remove{{{"at", "string", "the cell", false}}};
        static constexpr std::array<control::CatalogEntry, 3> all{{
            {{"board.set", openas::Effect::reversible, false}, "Set a cell", set, "json", control::Cost::instant, "board.set with the value before", false, false, false},
            {{"board.move", openas::Effect::reversible, false}, "Rename a cell", move, "json", control::Cost::instant, "board.move back", false, false, false},
            {{"board.remove", openas::Effect::reversible, false}, "Take a cell out", remove, "json", control::Cost::instant, "board.set", false, false, false},
        }};
        return all;
    }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override {
        const std::string at = request["at"].text().value_or("");
        ++writes;
        if (operation == "board.move") {
            const std::string to = request["to"].text().value_or("");
            cells.erase(at), cells.insert(to);
            answer.changed(at, {}, "move", agent::json_text(to));
        } else if (operation == "board.remove") {
            cells.erase(at);
            answer.changed(at, {}, "remove");
        } else {
            answer.changed(at, "value", "set", agent::json_text(request["value"].text().value_or("")));
        }
        answer.data("{}");
        answer.result();
    }
    agent::Facets facets() const noexcept override { return {.operations = true, .structure = true}; }
    std::optional<Place> place_of(const agent::Request& request) const override {
        const std::string at = request["at"].text().value_or("");
        if (at.empty()) return std::nullopt;
        return Place{.address = at, .property = request.op == "board.set" ? "value" : "", .reach = {}};
    }
    std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view address) override {
        if (!address.empty() && !cells.contains(std::string(address))) return std::unexpected(std::string("no such cell"));
        return std::vector<agent::DesignNode>{};
    }
    std::set<std::string> cells{"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l"};
    int                   writes = 0;
};

std::string ask(agent::Session& session, std::string_view line) {
    std::string out;
    session.request(line, [&](std::string_view record) { out += record, out += '\n'; });
    return out;
}

bool done(std::string_view answer) { return answer.contains("\"exitCode\":0"); }

// A project's books, and a session of a person's and of two agents' on them.
struct Room {
    Board                                 board;
    std::shared_ptr<agent::Changes>       changes = std::make_shared<agent::Changes>();
    std::shared_ptr<agent::Annotations>   annotations = std::make_shared<agent::Annotations>();
    std::shared_ptr<agent::Claims>        claims = std::make_shared<agent::Claims>();
    agent::SubjectSession                 alice = session({openas::Kind::person, "alice", {}});
    agent::SubjectSession                 bo = session({openas::Kind::agent, "bo", {}});
    agent::SubjectSession                 cy = session({openas::Kind::agent, "cy", {}});

    agent::SubjectSession session(openas::Actor actor) {
        return agent::SubjectSession({&board}, {.actor = std::move(actor), .changes = changes, .annotations = annotations, .claims = claims});
    }
    // alice marks the cells, in one review, and hands it over.
    void review(std::initializer_list<std::pair<std::string_view, std::string_view>> marks) {
        expect(done(ask(alice, R"({"op":"review.begin"})")));
        for (const auto& [at, asks] : marks)
            expect(done(ask(alice, std::format(R"({{"op":"annotate","subject":"board","at":"{}","text":"mark {}","asks":"{}"}})", at, at, asks))));
        expect(done(ask(alice, R"({"op":"review.submit","words":"see them"})")));
    }
    std::uint64_t mark_at(std::string_view at) const {
        for (const agent::Annotation& one : annotations->read({.subject = "board", .at = at}))
            if (one.mark) return one.id;
        return 0;
    }
};

}  // namespace

static UTest cases{"meng.agent.review", [] {
    "a review being made holds nothing and says nothing of its marks"_test = [] {
        Room room;
        expect(done(ask(room.alice, R"({"op":"review.begin"})")));
        const std::string put = ask(room.alice, R"({"op":"annotate","subject":"board","at":"a","text":"secret words","asks":"keep","box":[0,0,0.5,1]})");
        expect(done(put) && put.contains("\"number\":1")) << put;
        const std::string wrote = ask(room.bo, R"({"op":"board.set","at":"a","value":"new"})");
        expect(done(wrote)) << "work is never refused for a draft";
        expect(wrote.contains("\"state\":\"making\"") && wrote.contains("person:alice")) << wrote;
        expect(!wrote.contains("secret") && !wrote.contains("\"marks\"")) << wrote;
        expect(!ask(room.bo, R"({"op":"board.set","at":"a","value":"again"})").contains("\"review\"")) << "told once";
        expect(eq(room.board.writes, 2));
        const std::string reviews = ask(room.bo, R"({"op":"reviews"})");
        expect(reviews.contains("\"state\":\"making\"") && !reviews.contains("secret") && !reviews.contains("\"marks\"")) << reviews;
        expect(!ask(room.bo, R"({"op":"annotations"})").contains("secret"));
        expect(!ask(room.bo, R"({"op":"acts"})").contains("secret"));
        expect(ask(room.alice, R"({"op":"reviews"})").contains("secret words")) << "its reviewer's";
        expect(!room.annotations->awaits("agent:bo"));
        expect(ask(room.bo, R"({"op":"claim","list":true})").contains("\"held\":[]"));
    };

    "handed over, each mark comes whole with what happened at its place since the version"_test = [] {
        Room room;
        expect(done(ask(room.bo, R"({"op":"board.set","at":"a","value":"old"})")));
        expect(done(ask(room.alice, R"({"op":"review.begin"})")));
        expect(done(ask(room.bo, R"({"op":"board.set","at":"a","value":"since"})")));
        expect(done(ask(room.alice,
                        R"({"op":"annotate","subject":"board","at":"a","text":"keep the width","box":[0.1,0,0.4,1],"ink":[[0.1,0.3,0.2,0.4]],"pictures":["1.png"],"seen":{"size":[1280,800],"scale":1.25,"source":"app/bar.ts:58","values":{"basis":380}}})")));
        expect(done(ask(room.alice, R"({"op":"review.submit"})")));
        expect(room.annotations->awaits("agent:bo"));
        const std::string told = ask(room.cy, R"({"op":"board.set","at":"l","value":"elsewhere"})");
        expect(told.contains("\"state\":\"submitted\"") && told.contains("keep the width") && told.contains("app/bar.ts:58")) << told;
        expect(told.contains("\"since\":[{\"version\":2,\"by\":\"agent:bo\",\"at\":\"a\",\"changed\":[\"value\"]}]")) << told;
        expect(told.contains("\"suggested\":\"agent:bo\"") && told.contains("\"ink\":[[0.1,0.3,0.2,0.4]]") && told.contains("1.png")) << told;
        expect(!ask(room.cy, R"({"op":"board.set","at":"l","value":"more"})").contains("\"review\""));
    };

    "ten marks name ten places without a picture"_test = [] {
        Room room;
        room.review({{"a", "change"}, {"b", "change"}, {"c", "change"}, {"d", "change"}, {"e", "change"}, {"f", "change"}, {"g", "question"}, {"h", "change"}, {"i", "keep"}, {"j", "change"}});
        const std::string work = room.annotations->work("agent:bo", *room.changes);
        const auto parsed = mlibs::json::Document::parse(work, "work");
        expect(fatal(parsed.has_value()));
        std::string places;
        for (const auto& mark : parsed->root().items().front()["marks"].items()) places += mark["address"].text().value_or("?");
        expect(eq(places, std::string("abcdefghij")));
    };

    "a kept place is held from the submission until its reviewer lets it go"_test = [] {
        Room room;
        room.review({{"a", "keep"}});
        const std::string refused = ask(room.bo, R"({"op":"board.set","at":"a","value":"x"})");
        expect(!done(refused) && refused.contains("\"held_by\":\"person:alice\"") && refused.contains("\"next\"")) << refused;
        expect(eq(room.board.writes, 0));
        expect(eq(room.changes->last(), std::uint64_t{0}));
        expect(ask(room.bo, R"({"op":"claim","list":true})").contains("\"kind\":\"review\""));
        expect(!done(ask(room.bo, R"({"op":"claim","subject":"board","at":"a"})")));
        expect(done(ask(room.bo, R"({"op":"board.set","at":"b","value":"x"})"))) << "elsewhere";
        expect(done(ask(room.alice, R"({"op":"board.set","at":"a","value":"mine"})"))) << "a person is never held";
        expect(!done(ask(room.bo, std::format(R"({{"op":"review.take","mark":{}}})", room.mark_at("a"))))) << "nothing to take";
        expect(done(ask(room.alice, std::format(R"({{"op":"resolve","id":{}}})", room.mark_at("a")))));
        expect(done(ask(room.bo, R"({"op":"board.set","at":"a","value":"x"})")));
    };

    "a mark taken is its taker's until done, and records what was made for it"_test = [] {
        Room room;
        room.review({{"a", "change"}, {"b", "change"}});
        const std::uint64_t first = room.mark_at("a"), second = room.mark_at("b");
        expect(done(ask(room.bo, R"({"op":"board.set","at":"a","value":"open"})"))) << "an open mark holds nothing";
        const std::string unnamed = ask(room.bo, std::format(R"({{"op":"board.set","at":"a","value":"x","mark":{}}})", first));
        expect(!done(unnamed) && unnamed.contains("review.take")) << unnamed;
        const std::string took = ask(room.bo, std::format(R"({{"op":"review.take","mark":{}}})", first));
        expect(done(took) && took.contains("\"taker\":\"agent:bo\"") && took.contains("\"since\"")) << took;
        expect(!done(ask(room.cy, R"({"op":"board.set","at":"a","value":"y"})")));
        expect(!done(ask(room.cy, std::format(R"({{"op":"review.take","mark":{}}})", first))));
        expect(done(ask(room.cy, std::format(R"({{"op":"review.take","mark":{}}})", second))));
        expect(done(ask(room.bo, std::format(R"({{"op":"board.set","at":"a","value":"made","mark":{}}})", first))));
        const std::uint64_t batch = room.changes->read({.since = 0, .subject = "board", .at = "a"}).back().batch;
        expect(room.annotations->find(first)->mark->batches == std::vector<std::uint64_t>{batch});

        // Asked back, answered, done.
        expect(done(ask(room.bo, std::format(R"({{"op":"annotate","id":{},"text":"which width?","ask":true}})", first))));
        expect(room.annotations->find(first)->mark->state == agent::MarkState::asked);
        expect(!room.annotations->awaits("agent:bo"));
        expect(done(ask(room.alice, std::format(R"({{"op":"annotate","id":{},"text":"the narrow one"}})", first))));
        expect(room.annotations->awaits("agent:bo"));
        expect(room.annotations->work("agent:bo", *room.changes).contains("the narrow one"));
        expect(!room.annotations->awaits("agent:bo")) << "read";
        const std::string finished = ask(room.bo, std::format(R"({{"op":"review.done","mark":{}}})", first));
        expect(done(finished) && finished.contains(std::format("\"batches\":[{}]", batch))) << finished;
        expect(done(ask(room.cy, R"({"op":"board.set","at":"a","value":"after"})"))) << "let go when done";
        expect(ask(room.alice, R"({"op":"reviews"})").contains("\"progress\":{\"done\":1,\"of\":2}"));
    };

    "a transaction's batch is recorded on the mark it names"_test = [] {
        Room room;
        room.review({{"a", "change"}});
        const std::uint64_t mark = room.mark_at("a");
        expect(done(ask(room.bo, std::format(R"({{"op":"review.take","mark":{}}})", mark))));
        expect(done(ask(room.bo, R"({"op":"begin"})")));
        expect(done(ask(room.bo, std::format(R"({{"op":"board.set","at":"a","value":"1","mark":{}}})", mark))));
        expect(done(ask(room.bo, std::format(R"({{"op":"board.set","at":"b","value":"2","mark":{}}})", mark))));
        expect(room.annotations->find(mark)->mark->batches.empty());
        expect(done(ask(room.bo, R"({"op":"commit"})")));
        expect(eq(room.annotations->find(mark)->mark->batches.size(), std::size_t{1}));
    };

    "a mark follows its node: moved, held where it goes; taken out, said gone"_test = [] {
        Room room;
        expect(done(ask(room.alice, R"({"op":"review.begin"})")));
        // Moved and taken out after the picture was held: still marked as the picture had them.
        expect(done(ask(room.bo, R"({"op":"board.move","at":"c","to":"z"})")));
        expect(done(ask(room.bo, R"({"op":"board.remove","at":"d"})")));
        expect(done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"c","text":"moved","asks":"keep"})")));
        expect(done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"d","text":"gone"})")));
        expect(!done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"nowhere","text":"never there"})")));
        expect(done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"e","text":"later","asks":"keep"})")));
        expect(done(ask(room.alice, R"({"op":"review.submit"})")));
        const std::string work = room.annotations->work("agent:cy", *room.changes);
        expect(work.contains(R"("address":"z")") && work.contains(R"("changed":["move"])")) << work;
        expect(work.contains(R"("detached":true)") && work.contains(R"("changed":["remove"])")) << work;
        expect(!done(ask(room.cy, R"({"op":"board.set","at":"z","value":"x"})")));
        expect(done(ask(room.alice, R"({"op":"board.move","at":"e","to":"y"})")));
        expect(!done(ask(room.cy, R"({"op":"board.set","at":"y","value":"x"})")));
        expect(done(ask(room.cy, R"({"op":"board.set","at":"e","value":"x"})")));
        expect(done(ask(room.alice, R"({"op":"board.remove","at":"y"})")));
        expect(done(ask(room.cy, R"({"op":"board.set","at":"y","value":"x"})"))) << "what is gone holds nothing";
    };

    "drafts are edited, taken out and kept when the review is left"_test = [] {
        Room room;
        expect(!done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"a","text":"x","asks":"keep"})"))) << "no review";
        expect(done(ask(room.alice, R"({"op":"review.begin"})")));
        expect(!done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"a","text":"x","asks":"maybe"})")));
        expect(!done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"a","text":"x","pictures":["../up.png"]})")));
        expect(done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"a","text":"x"})")));
        expect(done(ask(room.alice, R"({"op":"annotate","subject":"board","at":"b","text":"y"})")));
        const std::uint64_t first = room.mark_at("a"), second = room.mark_at("b");
        expect(done(ask(room.alice, std::format(R"({{"op":"annotate","id":{},"text":"better","asks":"question"}})", first))));
        expect(done(ask(room.alice, std::format(R"({{"op":"annotate","id":{},"remove":true}})", second))));
        expect(!done(ask(room.bo, std::format(R"({{"op":"annotate","id":{},"text":"?"}})", first)))) << "not another's to answer";
        expect(done(ask(room.alice, R"({"op":"review.leave"})")));
        expect(!ask(room.bo, R"({"op":"reviews"})").contains("better"));
        expect(done(ask(room.alice, R"({"op":"review.begin"})")));
        expect(done(ask(room.alice, R"({"op":"review.submit"})")));
        const std::string reviews = ask(room.bo, R"({"op":"reviews"})");
        expect(reviews.contains("better") && reviews.contains(R"("asks":"question")") && !reviews.contains("\"text\":\"y\"")) << reviews;
        expect(!done(ask(room.alice, R"({"op":"review.submit"})"))) << "none being made";
    };

    "the book kept as a text and put back in another session: remarks, a review handed over and one being made, as long ago as they were"_test = [] {
        agent::Annotations book;
        agent::Changes changes;
        const std::uint64_t talk = book.add("board", "a", "value", {.by = "person:alice", .text = "warmer?", .at = 10});
        expect(book.reply(talk, {.by = "agent:bo", .text = "done \"so\"", .at = 12}).has_value());
        const std::uint64_t first = book.begin("person:alice", 0, "41", 3.5, 20);
        agent::Mark mark{};
        mark.asks = agent::Asks::keep, mark.box = {0.25, 0, 0.5, 1}, mark.ink = {{0, 0, 1, 1}}, mark.with = {"c"}, mark.puts = {{"value", "\"warm\""}}, mark.seen = {.version = "41", .time = 3.5, .size = {{900, 600}}, .scale = 2, .source = "app.ts:5", .values = {}, .picture = "1.png"};
        const std::uint64_t kept = book.put(first, "board", "b", "", {.by = "person:alice", .text = "stays", .at = 21}, mark, changes);
        expect(book.submit("person:alice", "all fine", 25, changes).has_value());
        const std::uint64_t second = book.begin("person:alice", 0, "", {}, 30);
        const std::uint64_t draft = book.put(second, "board", "c", "", {.by = "person:alice", .text = "half a", .at = 31}, {}, changes);

        const std::string text = book.kept(40, 1000);
        agent::Annotations again;
        const auto read = again.restore(text, 2, 1060, 0);  // a minute later, the clock two seconds old
        expect(fatal(read.has_value())) << (read ? "" : read.error());
        const auto thread = again.find(talk);
        expect(fatal(thread && thread->thread.size() == 2u));
        expect(thread->thread[1].text == "done \"so\"" && thread->thread[1].by == "agent:bo" && thread->property == "value" && thread->thread[0].at == 2 - 60 - 30.0) << thread->thread[0].at;
        const auto mark_again = again.find(kept);
        expect(fatal(mark_again && mark_again->mark.has_value()));
        expect(mark_again->mark->state == agent::MarkState::open && mark_again->mark->asks == agent::Asks::keep && mark_again->mark->box == mark.box && mark_again->mark->ink == mark.ink &&
               mark_again->mark->with == mark.with && mark_again->mark->puts == mark.puts && mark_again->mark->seen.size == mark.seen.size && mark_again->mark->seen.source == "app.ts:5");
        expect(again.review(first)->state == agent::ReviewState::submitted && again.review(first)->words == "all fine" && again.review(first)->version == "41");
        expect(again.awaits("agent:bo")) << "handed over and not done: told to who comes";
        // The one being made is gone on with, its draft there; nothing new has the number of something old.
        expect(eq(again.begin("person:alice", 0, "", {}, 3), second) && again.find(draft)->mark->state == agent::MarkState::draft);
        expect(again.add("board", "a", "", {.by = "agent:bo", .text = "new", .at = 3}) > draft);
        expect(agent::Annotations{}.kept(1, 1).empty() && !again.restore("[]", 0, 0, 0) && again.find(talk).has_value()) << "what does not read changes nothing";
    };

    "the review requests are described and found; an answer is no slower for a review"_test = [] {
        Room room;
        expect(ask(room.bo, R"({"op":"describe","subject":"review"})").contains("do-a-mark"));
        expect(ask(room.bo, R"({"op":"describe","operation":"review.take"})").contains("\"mark\""));
        expect(ask(room.bo, R"({"op":"find","q":"take a mark of a review"})").contains("review.take"));
        const auto timed = [&] {
            const auto start = std::chrono::steady_clock::now();
            for (int index = 0; index < 200; ++index) (void)ask(room.bo, R"({"op":"board.set","at":"a","value":"x"})");
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 200;
        };
        const double without = timed();
        room.review({{"b", "keep"}, {"c", "change"}});
        expect(timed() - without <= 5.0);
    };
}};
