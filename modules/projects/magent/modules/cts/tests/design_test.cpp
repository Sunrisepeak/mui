// The design service's contract (meng.agent.design@1) on the suite's own sample domain, the poster: every case passes;
// a subject whose write names an operation its catalog lacks fails by name; one without a preview leaves those cases
// unsupported, never passed; the kernel's facet requests are refused with their ways out where nothing is designed.
import std;
import openas;
import meng.agent.cts;
import meng.agent.control;
import mlibs.json;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace agent = meng::agent;
namespace contract = meng::agent::cts;
namespace control = meng::agent::control;
using mlibs::cts::Status;

namespace {

// The poster, but a fault given: its writes name `poster.paint`, which its catalog lacks; or it draws nothing.
class Faulty final : public agent::DesignSubject {
public:
    enum class Fault { stray_write, no_preview };
    explicit Faulty(Fault fault) : fault_(fault) {}
    std::string_view name() const noexcept override { return "faulty"; }
    std::string_view interface_name() const noexcept override { return poster_.interface_name(); }
    agent::Capabilities capabilities() const noexcept override { return poster_.capabilities(); }
    std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return poster_.operations(); }
    void operate(std::string_view operation, const agent::Request& request, agent::Answer& answer) override { poster_.operate(operation, request, answer); }
    agent::Facets facets() const noexcept override {
        agent::Facets facets = poster_.facets();
        if (fault_ == Fault::no_preview) facets.preview = false;
        return facets;
    }
    agent::Sources* sources() noexcept override { return poster_.sources(); }
    std::expected<std::vector<agent::DesignNode>, std::string> children(std::string_view address) override { return poster_.children(address); }
    std::vector<agent::NodeKind> kinds() const override { return poster_.kinds(); }
    std::expected<std::vector<agent::DesignProperty>, std::string> properties(std::string_view address) override {
        auto properties = poster_.properties(address);
        if (properties && fault_ == Fault::stray_write)
            for (auto& property : *properties)
                if (auto at = property.write.find("poster.set"); at != std::string::npos) property.write.replace(at, 10, "poster.paint");
        return properties;
    }
    std::expected<agent::DesignTime, std::string> time(std::string_view at) override { return poster_.time(at); }
    std::vector<std::string> formats() const override { return poster_.formats(); }
    std::expected<agent::Picture, std::string> preview(const agent::PreviewAsk& ask) override { return poster_.preview(ask); }
    std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override { return poster_.at(of, x, y, time); }
    std::expected<std::vector<agent::DesignBox>, std::string> boxes(std::string_view of, double time) override { return poster_.boxes(of, time); }
    std::optional<Place> place_of(const agent::Request& request) const override { return poster_.place_of(request); }
    std::expected<std::unique_ptr<agent::Design>, std::string> version(const std::map<std::string, std::string>& texts) override { return poster_.version(texts); }
    std::expected<std::vector<agent::DesignAsset>, std::string> assets() override { return poster_.assets(); }

private:
    contract::Poster poster_;
    Fault fault_;
};

contract::DesignProbe faulty(Faulty::Fault fault) {
    contract::DesignProbe probe = contract::Poster::probe();
    probe.make = [fault] { return std::make_unique<Faulty>(fault); };
    return probe;
}

// Every record a session answered to one line.
std::vector<std::string> asked(agent::Session& session, std::string_view line) {
    std::vector<std::string> out;
    session.request(line, [&](std::string_view record) { out.emplace_back(record); });
    return out;
}

}  // namespace

static UTest cases{"agent.design", [] {
    contract::declare_design(contract::Poster::probe(), {.subject = "poster"});

    "a write naming what the catalog lacks fails the contract by name; a facet lacked is unsupported, never passed"_test = [] {
        const auto stray = mlibs::cts::tally([] { contract::declare_design(faulty(Faulty::Fault::stray_write), {.subject = "stray"}); });
        expect(stray.find("design.props.writes") && stray.find("design.props.writes")->status == Status::failed);
        expect(stray.find("design.tree.walk") && stray.find("design.tree.walk")->status == Status::passed);
        const auto blind = mlibs::cts::tally([] { contract::declare_design(faulty(Faulty::Fault::no_preview), {.subject = "blind"}); });
        expect(blind.find("design.preview.same") && blind.find("design.preview.same")->status == Status::unsupported);
        expect(blind.find("design.at.drawn") && blind.find("design.at.drawn")->status == Status::unsupported);
        expect(eq(blind.count(Status::failed), std::size_t{0}));
    };

    "a write is filled where its places are; one with a place left empty is refused"_test = [] {
        const auto filled = agent::fill(R"({"op":"poster.set","at":"sky/sun","property":"x","value":{"$value":{}}})", {.value = "12.5"});
        expect(filled.has_value() && *filled == R"({"op":"poster.set","at":"sky/sun","property":"x","value":12.5})") << (filled ? *filled : filled.error());
        const auto moved = agent::fill(R"({"op":"poster.move","at":{"$address":{}},"parent":{"$parent":{}},"index":{"$index":{}}})",
                                       {.parent = "sky", .address = "ground/house", .index = 0});
        expect(moved.has_value() && *moved == R"({"op":"poster.move","at":"ground/house","parent":"sky","index":0})") << (moved ? *moved : moved.error());
        expect(!agent::fill(R"({"op":"poster.set","value":{"$value":{}}})", {}).has_value()) << "no value given for `$value`";
        expect(agent::operation_of(*filled) == "poster.set");
    };

    "the facets are kernel requests: refused where nothing is designed, a lacking one named with what the subject has"_test = [] {
        contract::Poster poster;
        agent::CatalogSubject bare("bare", "bare@1", poster.operations());
        agent::SubjectSession none({&bare});
        const auto lines = asked(none, R"({"op":"tree"})");
        expect(!lines.empty() && lines.front().contains("\"code\":\"invalid-argument\"") && lines.front().contains("no subject here is designed")) << lines.front();
        Faulty blind(Faulty::Fault::no_preview);
        agent::SubjectSession session({&blind});
        const auto refused = asked(session, R"({"op":"preview","subject":"faulty"})");
        expect(refused.front().contains("has no `preview` facet") && refused.front().contains("structure")) << refused.front();
        // Frugal: a picture's hash without its bytes; a node's properties by name, briefly.
        agent::SubjectSession reading({&poster});
        const auto hashed = asked(reading, R"({"op":"preview","subject":"poster","time":0.5,"bytes":false})");
        expect(hashed.front().contains("\"hash\":") && !hashed.front().contains("\"bytes\"")) << hashed.front();
        const auto brief = asked(reading, R"({"op":"props","subject":"poster","at":"sky/sun","names":["fill"],"brief":true})");
        expect(brief.front().contains("\"fill\"") && !brief.front().contains("\"write\"") && !brief.front().contains("\"x\"")) << brief.front();
    };

    "an edit from the facets is the agent's request: the same text, the same record, and the picture follows"_test = [] {
        contract::Poster poster;
        agent::SubjectSession session({&poster});
        const auto before = asked(session, R"({"op":"preview","subject":"poster","time":0.5,"bytes":false})").front();
        const auto set = asked(session, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})");
        expect(set.back().contains("\"exitCode\":0")) << set.back();
        expect(poster.text().contains(R"("fill":"#3366ff")"));
        const auto after = asked(session, R"({"op":"preview","subject":"poster","time":0.5,"bytes":false})").front();
        expect(before != after) << "the picture changed with the fill";
        const auto drawn = asked(session, R"({"op":"at","subject":"poster","x":40,"y":50,"time":1})");
        expect(drawn.front().contains(R"("address":"ground/house")") && drawn.front().contains(R"("bearing":["ground"])")) << drawn.front();
        const auto early = asked(session, R"({"op":"at","subject":"poster","x":40,"y":50,"time":0.25})");
        expect(early.front().contains(R"("address":null)")) << "the house is not shown yet: " << early.front();
    };
    "a place held: an agent's write there waits, told when to try again; a person's write takes an agent's claim over"_test = [] {
        contract::Poster poster;
        auto claims = std::make_shared<agent::Claims>();
        double clock = 0;
        const auto now = [&clock] { return clock; };
        agent::SubjectSession person({&poster}, {.actor = {openas::Kind::person, "ana", {}}, .claims = claims, .clock = now});
        agent::SubjectSession helper({&poster}, {.actor = {openas::Kind::agent, "helper", {}}, .claims = claims, .clock = now});
        const auto ended = [](const std::vector<std::string>& records) { return records.empty() ? std::string() : records.back(); };
        const auto joined = [](const std::vector<std::string>& records) {
            std::string out;
            for (const std::string& record : records) out += record;
            return out;
        };
        // The person's gesture on the sun's fill: a short lease.
        expect(ended(asked(person, R"({"op":"claim","subject":"poster","at":"sky/sun","property":"fill","intent":"dragging","seconds":2})")).contains("\"exitCode\":0"));
        const std::string refused = joined(asked(helper, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})"));
        expect(refused.contains("\"code\":\"refused\"") && refused.contains("\"retry_after\":2.000") && refused.contains("person:ana")) << refused;
        expect(!poster.text().contains("#3366ff"));
        expect(ended(asked(helper, R"({"op":"poster.set","at":"sky/sun","property":"x","value":50})")).contains("\"exitCode\":0")) << "another property is free";
        clock = 3;  // the lease ran out: the write goes
        expect(ended(asked(helper, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})")).contains("\"exitCode\":0"));
        expect(poster.text().contains("#3366ff"));
        // An agent's claim does not hold a person: the person's write takes it over.
        expect(ended(asked(helper, R"({"op":"claim","subject":"poster","at":"sky/sun","property":"fill","seconds":30})")).contains("\"exitCode\":0"));
        expect(ended(asked(person, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#000000"})")).contains("\"exitCode\":0"));
        const std::string listed = joined(asked(helper, R"({"op":"claim","list":true})"));
        expect(listed.contains("\"held\":[]")) << listed;
    };

    "two states differ by address: the fewest moved that account for an order, a node added and removed, a value"_test = [] {
        const auto state = [](std::vector<std::string> order) {
            agent::DesignState out;
            for (std::size_t index = 0; index < order.size(); ++index) out.nodes[order[index]] = {.kind = "step", .parent = "", .index = index, .values = {{"x", "1"}}};
            return out;
        };
        const auto rotated = agent::diff(state({"a", "b", "c", "d"}), state({"b", "c", "d", "a"}));
        expect(rotated.size() == 1 && rotated.front().address == "a" && rotated.front().kind == agent::DesignChange::Kind::moved) << "a taken to the end";
        expect(rotated.front().before == R"({"parent":"","index":0})" && rotated.front().after == R"({"parent":"","index":3})") << rotated.front().after;
        agent::DesignState after = state({"a", "c", "e"});
        after.nodes["c"].values["x"] = "1.0";  // the same value, written another way
        after.nodes["a"].values["x"] = "2";
        const auto changed = agent::diff(state({"a", "b", "c"}), after);
        std::vector<std::string> said;
        for (const auto& change : changed) said.push_back(std::format("{} {} {}", agent::change_name(change.kind), change.address, change.property));
        expect(said == std::vector<std::string>{"changed a x", "removed b ", "added e "}) << said.size();
    };

    "diff: another state of the poster against now, by address, as any designed subject answers it"_test = [] {
        contract::Poster poster;
        agent::SubjectSession session({&poster});
        const std::string before = std::format(R"({{"poster.json":{}}})", agent::json_text(poster.text()));
        for (const std::string_view line : {R"({"op":"poster.move","at":"ground","parent":"","index":0})", R"({"op":"poster.insert","parent":"sky","kind":"circle","id":"moon"})",
                                            R"({"op":"poster.remove","at":"ground/field"})", R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})"})
            expect(asked(session, line).back().contains("\"exitCode\":0")) << line;
        const std::string answer = asked(session, std::format(R"({{"op":"diff","subject":"poster","from":{}}})", before)).front();
        expect(answer.contains(R"({"address":"ground","change":"moved","before":{"parent":"","index":1},"after":{"parent":"","index":0}})")) << answer;
        expect(answer.contains(R"({"address":"ground/field","change":"removed","before":"shape","after":null})")) << answer;
        expect(answer.contains(R"({"address":"sky/moon","change":"added","before":null,"after":"shape"})")) << answer;
        expect(answer.contains(R"({"address":"sky/sun","change":"changed","property":"fill","before":"#ffcc33","after":"#3366ff"})")) << answer;
        expect(answer.contains(R"("count":4,"whole":true)")) << "nothing else: " << answer;
        const std::string under = asked(session, std::format(R"({{"op":"diff","subject":"poster","from":{},"at":"sky"}})", before)).front();
        expect(under.contains("sky/moon") && !under.contains("ground/field")) << "`at`: under the node alone: " << under;
        const std::string paged = asked(session, std::format(R"({{"op":"diff","subject":"poster","from":{},"limit":1}})", before)).front();
        expect(paged.contains(R"("cursor":1)")) << paged;
    };

    "claim units: a write reaches its shape's span and box; claims elsewhere in time or space stand beside it"_test = [] {
        agent::Claims book;
        const auto on = [](std::optional<std::array<double, 2>> span, std::optional<std::array<double, 4>> region = std::nullopt) {
            return agent::ClaimRequest{.part = "doc/track", .property = "", .subtree = true, .intent = {}, .seconds = 30, .reach = {.span = span, .region = region}};
        };
        expect(book.claim(on(std::array{0.0, 2.0}), "agent:a", 0).has_value());
        expect(book.claim(on(std::array{2.0, 4.0}), "agent:b", 0).has_value()) << "[0, 2) and [2, 4) share no moment";
        expect(!book.claim(on(std::array{1.0, 1.0}), "agent:c", 0).has_value()) << "the moment 1 is a's";
        expect(!book.claim(on(std::nullopt), "agent:c", 0).has_value()) << "the whole track meets both";
        expect(book.claim(on(std::array{0.0, 1.0}, std::array{0.0, 0.0, 10.0, 10.0}), "agent:a", 0).has_value()) << "a's own, a claim beside its span";
        expect(!book.claim(on(std::nullopt, std::array{0.0, 0.0, 10.0, 10.0}), "agent:c", 0).has_value()) << "an area at every moment meets b's span";
        expect(book.claim(on(std::array{0.0, 1.0}, std::array{20.0, 0.0, 10.0, 10.0}), "agent:b", 0).has_value() == false) << "a holds [0, 2) whole";
        expect(agent::overlap({.span = std::nullopt, .region = std::array{0.0, 0.0, 10.0, 10.0}}, {.span = std::nullopt, .region = std::array{5.0, 5.0, 1.0, 1.0}}));
        expect(!agent::overlap({.span = std::nullopt, .region = std::array{0.0, 0.0, 10.0, 10.0}}, {.span = std::nullopt, .region = std::array{10.0, 0.0, 5.0, 5.0}}))
            << "edge to edge: apart";
        expect(!agent::read_reach(std::vector{2.0, 1.0}, std::nullopt).has_value() && !agent::read_reach(std::nullopt, std::vector{0.0, 0.0, -1.0, 1.0}).has_value());

        contract::Poster poster;
        auto claims = std::make_shared<agent::Claims>();
        const auto now = [] { return 1.0; };
        agent::SubjectSession holder({&poster}, {.actor = {openas::Kind::agent, "holder", {}}, .claims = claims, .clock = now});
        agent::SubjectSession writer({&poster}, {.actor = {openas::Kind::agent, "writer", {}}, .claims = claims, .clock = now});
        const auto done = [](agent::Session& session, std::string_view line) { return asked(session, line).back().contains("\"exitCode\":0"); };
        // The ground's left half: the house (24…64) is in it, the field (0…160) reaches into it, the sun (112…144) is not.
        expect(done(holder, R"({"op":"claim","subject":"poster","at":"ground","subtree":true,"region":[0,0,80,96]})"));
        expect(!done(writer, R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#000000"})")) << "the house is held";
        expect(!done(writer, R"({"op":"poster.set","at":"ground/field","property":"fill","value":"#000000"})")) << "the field reaches into the half";
        expect(done(writer, R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#000000"})"));
        // The sky's first half second: the sun (shown 0…2) is in it; moving the house's start to 0.25 reaches it too.
        expect(done(holder, R"({"op":"claim","subject":"poster","at":"sky","subtree":true,"span":[0,0.5]})"));
        expect(!done(writer, R"({"op":"poster.set","at":"sky/sun","property":"x","value":10})"));
        const std::string listed = asked(holder, R"({"op":"claim","list":true})").front();
        expect(listed.contains(R"("part":"poster/sky","kind":"edit","property":"","span":[0,0.5])") && listed.contains(R"("region":[0,0,80,96])")) << listed;
        const std::string wrong = asked(holder, R"({"op":"claim","subject":"poster","at":"sky","span":[1]})").front();
        expect(wrong.contains("\"code\":\"invalid-argument\"") && wrong.contains("a span is [start, end]")) << wrong;
    };

    "sources: the texts whole and the state, what a participant keeps to go on offline; refused under places"_test = [] {
        contract::Poster poster;
        agent::SubjectSession session({&poster});
        const std::string read = asked(session, R"({"op":"sources","subject":"poster"})").front();
        const auto parsed = mlibs::json::Document::parse(read, "record");
        expect(fatal(parsed.has_value()));
        const auto data = parsed->root()["data"];
        expect(data["texts"].is_object() && data["texts"].size() >= 1u && data["state"].is_string()) << read;
        auto access = std::make_shared<control::Access>(control::policy_of(control::Level::edit, std::vector<std::string>{}));
        control::Restrictions sky;
        sky.places = std::vector<std::string>{"poster/sky"};
        agent::SubjectSession bounded({&poster}, {.access = access, .session = access->open_session(sky), .actor = {openas::Kind::agent, "ada", {}}});
        expect(asked(bounded, R"({"op":"sources","subject":"poster"})").back().contains("\"exitCode\":1")) << "the texts whole leave no place bounded";
    };

    "assets: the poster's patterns, the shapes filled with each, and each pattern's picture"_test = [] {
        contract::Poster poster;
        agent::SubjectSession session({&poster});
        const std::string listed = asked(session, R"({"op":"assets","subject":"poster"})").front();
        expect(listed.contains(R"("id":"brick","kind":"pattern")") && listed.contains(R"("license":"CC0-1.0")") && listed.contains(R"("used_by":["ground/house"])")) << listed;
        expect(asked(session, R"({"op":"assets","subject":"poster","at":"sky"})").front().contains(R"("assets":[])")) << "nothing in the sky uses one";
        const std::string picture = asked(session, R"({"op":"preview","subject":"poster","asset":"brick","bytes":false})").front();
        expect(picture.contains(R"("width":16,"height":16)")) << picture;
        expect(asked(session, R"({"op":"poster.set","at":"ground/house","property":"pattern","value":null})").back().contains("\"exitCode\":0"));
        expect(asked(session, R"({"op":"assets","subject":"poster"})").front().contains(R"("used_by":[])")) << "a pattern no shape uses any longer";
    };
    "a merge as the poster is made: other properties merge clean; the same property changed apart is a conflict, settled by an operation or kept"_test = [] {
        const auto directory = std::filesystem::temp_directory_path() / "meng-agent-cts-merge";
        std::error_code ignored;
        std::filesystem::remove_all(directory, ignored);
        contract::Poster poster;
        agent::History history(directory);
        agent::HistoryOperations operations(history, *poster.sources(), {.list = "history", .commit = "commit", .edit = "poster.set", .merge = "merge"});
        agent::SubjectSession session({&poster});
        const auto run = [&](std::string_view operation, std::string_view parameters) {
            auto parsed = mlibs::json::Document::parse(parameters, "parameters");
            expect(fatal(parsed.has_value()));
            return operations.run(operation, parsed->root(), "agent:a");
        };
        const auto set = [&](std::string_view line) { expect(asked(session, line).back().contains("\"exitCode\":0")) << line; };
        expect(run("commit", R"({"message":"the first"})").has_value());
        expect(run("branch", R"({"name":"other"})").has_value());
        set(R"({"op":"poster.set","at":"sky/sun","property":"fill","value":"#3366ff"})");
        expect(run("commit", R"({"message":"a blue sun"})").has_value());
        expect(run("switch", R"({"to":"other"})").has_value());
        set(R"({"op":"poster.set","at":"sky/sun","property":"x","value":90})");
        set(R"({"op":"poster.insert","parent":"sky","kind":"circle","id":"moon"})");
        expect(run("commit", R"({"message":"the sun moved, a moon"})").has_value());
        expect(run("switch", R"({"to":"main"})").has_value());
        const auto clean = run("merge", R"({"from":"other"})");
        expect(clean.has_value() && clean->contains(R"("kept":0)")) << (clean ? *clean : clean.error());
        expect(poster.text().contains(R"("id":"sun","kind":"circle","x":90)") && poster.text().contains("#3366ff") && poster.text().contains(R"("id":"moon")"))
            << "both sides' changes: " << poster.text();
        // The same property apart: nothing merged, the conflict by address with the request that takes theirs.
        set(R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#111111"})");
        expect(run("commit", R"({"message":"a dark house"})").has_value());
        expect(run("switch", R"({"to":"other"})").has_value());
        set(R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#eeeeee"})");
        expect(run("commit", R"({"message":"a light house"})").has_value());
        expect(run("switch", R"({"to":"main"})").has_value());
        const std::string before = poster.text();
        const auto apart = run("merge", R"({"from":"other"})");
        expect(!apart.has_value() && operations.refused_as == "conflict" && apart.error().contains("ground/house fill")) << (apart ? *apart : apart.error());
        expect(poster.text() == before) << "nothing merged";
        expect(operations.refused_next.contains(R"({"op":"poster.set","at":"ground/house","property":"fill","value":"#eeeeee"})"))
            << operations.refused_next;
        expect(operations.refused_next.contains(R"("keep":[{"address":"ground/house","property":"fill"}])")) << operations.refused_next;
        // Kept as ours: merged, the dark house stays.
        const auto kept = run("merge", R"({"from":"other","keep":[{"address":"ground/house","property":"fill"}]})");
        expect(kept.has_value() && kept->contains(R"("kept":1)") && poster.text().contains("#111111")) << (kept ? *kept : kept.error());
    };

    "a workspace merges each domain its own way: the poster by its structure, a text by lines, a conflict's address under its domain"_test = [] {
        struct Notes final : agent::Sources {
            std::map<std::string, std::string> now{{"notes.txt", "a\nb\nc\n"}};
            std::map<std::string, std::string> texts() override { return now; }
            std::expected<std::string, std::string> apply(const std::map<std::string, std::string>& texts, Reason) override {
                now = texts;
                return std::string("{}");
            }
            std::string state() override { return {}; }
        };
        contract::Poster poster;
        Notes notes;
        agent::Workspace workspace;
        expect(workspace.mount("poster", *poster.sources()).has_value() && workspace.mount("notes", notes).has_value());
        const auto base = workspace.texts();
        auto ours = base, theirs = base;
        ours["notes/notes.txt"] = "A\nb\nc\n";
        theirs["notes/notes.txt"] = "a\nb\nC\n";
        const std::string poster_text = base.at("poster/poster.json");
        ours["poster/poster.json"] = std::string(poster_text).replace(poster_text.find("#ffcc33"), 7, "#000000");
        theirs["poster/poster.json"] = std::string(poster_text).replace(poster_text.find("#ffcc33"), 7, "#ffffff");
        const auto merged = workspace.merge(base, ours, theirs);
        expect(fatal(merged.has_value() && merged->has_value()));
        expect((*merged)->texts.at("notes/notes.txt") == "A\nb\nC\n") << "by lines";
        expect(eq((*merged)->conflicts.size(), std::size_t{1}) && (*merged)->conflicts[0].address == "poster/sky/sun" && (*merged)->conflicts[0].property == "fill" &&
               (*merged)->conflicts[0].theirs == R"("#ffffff")");
    };
}};
