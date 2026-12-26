// A subject reached through a session (meng.agent:proxy): the kernel's design suite holds over the sample design reached
// so as it holds over the design itself; an operation's answer that comes later is given when it comes, and one owed
// when the session goes is ended saying why.
import std;
import mcpplibs.mtest;
import mlibs.cts;
import mlibs.json;
import meng.agent;
import meng.agent.control;
import meng.agent.cts;
import openas;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;

namespace {

// The poster in a session of its own, as a program elsewhere has it, and the proxy of it here.
struct Elsewhere {
    contract::Poster poster;
    agent::SubjectSession session{{&poster}};
};
struct Reached : private Elsewhere, public agent::ProxySubject {
    Reached() : agent::ProxySubject(Elsewhere::session, {.name = "poster", .interface_name = "meng.agent.cts.poster@1", .operations = Elsewhere::poster.operations(), .listing = {}, .guide = Elsewhere::poster.guide()}) {
        const auto met = meet(std::chrono::milliseconds(1000));
        expect(fatal(met.has_value())) << (met ? "" : met.error());
    }
};

// A session whose answers wait until they are let go.
struct Slow final : agent::Session {
    std::vector<std::function<void()>> held;
    int polls = 0;
    void request(std::string_view line, const agent::Reply& reply) override {
        const bool subjects = line.contains("\"subjects\"");
        auto answer = [reply, subjects] {
            if (subjects) reply(R"({"kind":"data","data":{"subjects":[{"name":"clock","interface":"clock@1","hash":"0000000000000007"}]}})");
            else {
                reply("a line that is no record");
                reply(R"({"kind":"notice","text":"half way"})");
                reply(R"({"kind":"data","data":{"hour":3,"changed":[{"at":"hand","property":"hour"}],"undo":{"op":"clock.set","hour":2}}})");
            }
            reply(R"({"kind":"result","exitCode":0})");
        };
        if (subjects) answer();
        else held.push_back(std::move(answer));
    }
    void poll() override { ++polls; }
};

const agent::control::Parameter hour[] = {{.name = "hour", .type = "integer", .doc = "0 to 23"}};
const agent::control::CatalogEntry clock_catalog[] = {{.operation = {.name = "clock.set", .effect = openas::Effect::reversible}, .summary = "Set the hour", .parameters = hour, .result = "json", .undoable = true}};

// A session whose subject answers a property that code computes.
struct Made final : agent::Session {
    void request(std::string_view line, const agent::Reply& reply) override {
        if (line.contains("\"subjects\""))
            reply(R"({"kind":"data","data":{"subjects":[{"name":"clock","interface":"clock@1","hash":"0000000000000007"}]}})");
        else
            reply(R"({"kind":"data","data":{"at":"hand","properties":[{"name":"hour","type":"number","value":3,"write":null,"computed":"src/stage.ts:41"}]}})");
        reply(R"({"kind":"result","exitCode":0})");
    }
    void poll() override {}
};

}  // namespace

UTest cases{"meng.agent.proxy", [] {
    "a property code computes says where, through a session, and has no write"_test = [] {
        Made session;
        agent::ProxySubject reached(session, {.name = "clock", .interface_name = "clock@1", .operations = clock_catalog, .listing = {}, .guide = {}});
        const auto met = reached.meet(std::chrono::milliseconds(1000));
        expect(fatal(met.has_value())) << (met ? "" : met.error());
        const auto properties = static_cast<agent::Design&>(reached).properties("hand");
        expect(fatal(properties.has_value() && properties->size() == 1)) << (properties ? "" : properties.error());
        expect(properties->front().computed == "src/stage.ts:41" && properties->front().write.empty()) << properties->front().computed;
    };

    agent::cts::DesignProbe through = contract::Poster::probe();
    through.make = [] { return std::make_unique<Reached>(); };
    contract::declare_design(through, {.subject = "reached"});

    "what is reached is what is there: the same structure and properties, and an edit through it is one there, undone by the request it answered"_test = [] {
        contract::Poster poster;
        Reached reached;
        const auto there = agent::read_state(poster), here = agent::read_state(reached);
        expect(fatal(there.has_value() && here.has_value())) << (here ? "" : here.error());
        expect(there->nodes.size() == here->nodes.size() && agent::diff(*there, *here).empty());
        agent::SubjectSession session({&reached});
        const auto probe = contract::Poster::probe();
        std::string said;
        const auto ask = [&](std::string request) {
            said.clear();
            session.request(request, [&](std::string_view record) { said += std::string(record) + "\n"; });
            return said;
        };
        const auto before = reached.state_hash();
        const auto properties = static_cast<agent::Design&>(reached).properties(probe.address);
        expect(fatal(properties.has_value()));
        const auto property = std::ranges::find(*properties, probe.property, &agent::DesignProperty::name);
        expect(fatal(property != properties->end()));
        expect(ask(*agent::fill(property->write, {.value = probe.value})).contains("\"exitCode\":0")) << said;
        reached.poll();
        expect(reached.state_hash() != before) << "its state is asked for again after a change";
        expect(ask(R"({"op":"changes"})").contains(probe.address.substr(0, probe.address.find('/')))) << said;
        expect(ask(R"({"op":"undo"})").contains("\"exitCode\":0")) << said;
        reached.poll();
        expect(eq(reached.state_hash(), before)) << "taken back there";
    };

    "an answer that comes later is given when it comes, on record then; what it changed and how it is taken back are this side's to know; its text is said to be content"_test = [] {
        Slow slow;
        std::vector<std::string> counted;
        agent::ProxySubject clock(slow, {.name = "clock", .interface_name = "clock@1", .operations = clock_catalog, .listing = {}, .guide = {}, .within = std::chrono::milliseconds(2),
                                         .content = "service", .answered = [&](std::string_view operation, double, bool failed) { counted.push_back(std::format("{} {}", operation, failed)); }});
        expect(!clock.here().has_value() && clock.meet(std::chrono::milliseconds(100)).has_value() && clock.here() == true && eq(clock.state_hash(), std::uint64_t{7}));
        const auto facts = std::make_shared<agent::Facts>();
        const auto changes = std::make_shared<agent::Changes>();
        agent::SubjectSession session({&clock}, {.facts = facts, .changes = changes});
        std::vector<std::string> records;
        session.request(R"({"op":"clock.set","hour":3})", [&](std::string_view record) { records.emplace_back(record); });
        expect(records.empty() && facts->last() == 1u && facts->read({}).empty()) << "asked, not answered";
        slow.held.front()();
        clock.poll();
        expect(fatal(eq(records.size(), std::size_t{3}))) << "notice, data, result";
        expect(records[0].contains("half way") && records[1].contains(R"("data":{"content":"service","hour":3)") && records[2].contains(R"("exitCode":0,"fact":1)")) << records[1] << records[2];
        expect(facts->read({}).size() == 1u && counted == std::vector<std::string>{"clock.set false"});
        const auto book = changes->read({});
        expect(book.size() == 1u && book.front().address == "hand" && book.front().undo.contains("\"hour\":2"));
        // What acts on one's writes has them all: an `undo` sent while one is under way waits for it and takes it back.
        records.clear();
        session.request(R"({"op":"clock.set","hour":5,"re":"set"})", [&](std::string_view record) { records.emplace_back(record); });
        session.request(R"({"op":"undo","re":"undo"})", [&](std::string_view record) { records.emplace_back(record); });
        expect(records.empty()) << "both wait";
        slow.held.back()();
        clock.poll();
        expect(slow.held.size() == 3u && std::ranges::any_of(records, [](const std::string& record) { return record.contains(R"("re":"set","exitCode":0)"); })) << "set, then its undo sent";
        slow.held.back()();
        clock.poll();
        expect(!records.empty() && records.back().contains(R"("re":"undo","exitCode":0)")) << (records.empty() ? "" : records.back());
        // One owed when the session goes.
        records.clear();
        session.request(R"({"op":"clock.set","hour":4})", [&](std::string_view record) { records.emplace_back(record); });
        clock.drop("the clock is gone");
        expect(records.size() == 2u && records[0].contains("the clock is gone") && records[1].contains("\"exitCode\":1")) << (records.empty() ? "" : records.front());
        slow.held.back()();
        clock.poll();
        expect(records.size() == 2u) << "an answer after its end is no one's";
    };

    "a session served over a stream: a request a line, its records a line each, until the input ends"_test = [] {
        contract::Poster poster;
        agent::SubjectSession session({&poster});
        std::istringstream in("{\"op\":\"subjects\",\"re\":1}\n\n{\"op\":\"tree\",\"subject\":\"poster\",\"re\":2}\r\n");
        std::ostringstream out;
        expect(eq(agent::serve(session, in, out), 0));
        std::vector<std::string> lines;
        std::istringstream said(out.str());
        for (std::string line; std::getline(said, line);) lines.push_back(line);
        expect(eq(lines.size(), std::size_t{4})) << out.str();
        for (const std::string& line : lines) expect(mlibs::json::Document::parse(line, "line").has_value()) << line;
        expect(lines[1].contains("\"re\":1") && lines[3].contains("\"re\":2"));
    };
}};
