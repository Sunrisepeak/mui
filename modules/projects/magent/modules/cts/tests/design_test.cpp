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
}};
