// meng.agent.cts — the agent contract as cases (D-174; the plan's §3.3): the
// eight native properties, checked on a subject through the same session an
// agent has. The suite knows no subject's operations: its owner hands it a
// probe — how one is made, and which of its requests show each property.
//
//     import meng.agent.cts;
//     namespace contract = meng::agent::cts;
//
//     const contract::Probe probe{
//         .make = [] { return std::make_unique<Game>(first_state()); },
//         .read = R"({"op":"world.observe"})",
//         .change = R"({"op":"world.step","steps":3})",
//         .preview = R"({"op":"world.branch","steps":30})",
//         .script = {R"({"op":"world.act","axis":[1]})", R"({"op":"world.step","steps":40})"},
//     };
//     contract::declare(probe, {.subject = "meng.runtime"});   // mtest's cases: meng.runtime/agent.read.pure, …
//     expect(contract::unsupported(game.capabilities()) == std::vector<std::string>{"agent.source.chain"});
//
// What a subject says it cannot do (its capabilities) is unsupported — skipped
// with the capability it lacks — never passed; what it says it can and its
// probe does not show fails.
export module meng.agent.cts;

import std;
export import mlibs.cts;
export import meng.agent;
import meng.agent.control;

export namespace meng::agent::cts {

// The contract the cases check, and its version.
inline constexpr std::string_view contract = "meng.agent.contract@1";

struct Probe {
    // A new subject, in the same first state each time (two are compared).
    std::function<std::unique_ptr<Subject>()> make;
    // Requests (one JSON line each) that show a property. One left empty is not shown: that fails the
    // cases of a capability the subject says it has.
    std::string read;                 // reads its state (observation)
    std::string change;               // changes it (control)
    std::string undo;                 // takes `change` back (history)
    std::string preview;              // what would be, the state untouched (preview)
    std::vector<std::string> script;  // plays it on: the same requests, the same bits (time)
    std::string explain;              // why the state `change` left is what it is (causes)
    std::string source;               // from something it put out to what made it (provenance)
    std::string budgeted;             // `read` asked within a budget (budget) …
    std::size_t budget = 0;           // … of this many bytes of answer
    // The subjects that stand beside it in a session (a lab's field and matter), kept by the one it is given: a
    // task's step that names another catalog's operation (`matter/matter.place`) runs on them. None: it alone.
    std::function<std::vector<Subject*>(Subject&)> beside;
};

// The capabilities a case may need, as Capabilities names them.
[[nodiscard]] bool has(const Capabilities& capabilities, std::string_view capability) noexcept;

// Every case against the probe's subject: mtest's conformance cases `<subject>/agent.<case>` (in a tally,
// counted). `who.subject` names it (its own name when none is given); what it has is its own capabilities.
void declare(const Probe& probe, mlibs::cts::Against who = {}, std::source_location at = std::source_location::current());

// The cases a subject with these capabilities leaves unsupported, in the suite's order: what a subject's
// tests pin, so that a capability given up is seen.
[[nodiscard]] std::vector<std::string> unsupported(const Capabilities& capabilities);
// How many cases the contract has.
[[nodiscard]] std::size_t case_count() noexcept;

// A design adapter's contract (D-160's L0, D-204's adapters): what a domain's sources must do for Live Design's
// history and a workspace to hold them — read the same twice, take their own texts back as no change, show an edit
// and take it back, refuse what does not read with nothing changed, and be the same from the same texts.
inline constexpr std::string_view sources_contract = "meng.agent.sources@1";

struct SourcesProbe {
    // New sources, in the same first state each time (two are compared).
    std::function<std::unique_ptr<Sources>()> make;
    // An edit that reads (path → text: among the sources, or one added), and one that does not.
    std::map<std::string, std::string> change, refused;
};

// Every case against the probe's sources: mtest's conformance cases `<subject>/sources.<case>`.
void declare_sources(const SourcesProbe& probe, mlibs::cts::Against who, std::source_location at = std::source_location::current());

// The design service's contract (meng.agent.design@1, D-338): a designed subject's facets read through a session as an
// agent and a generic editor read them — the tree walked whole and by pages, filtered by kind; every property typed
// and its value of its type; every write a request of the subject's own catalog, which done through a session
// changes the value it names and is on record, and whose inverse gives back the same texts byte for byte; spans
// within the length; the same moment drawn the same twice; a pixel traced to the node that drew it; the facets
// read only as a reading is allowed. A facet the subject does not have is unsupported, never passed.
inline constexpr std::string_view design_contract = design_protocol;

struct DesignProbe {
    // A new subject, in the same first state each time.
    std::function<std::unique_ptr<DesignSubject>()> make;
    // A value to write: the node, its property and the new value (JSON), unlike the value it has.
    std::string address, property, value;
    // The node whose picture and time are asked for (a document of several; empty: the subject's own), a pixel
    // of that picture at `time` (at scale 1), and the node that drew it.
    std::string picture;
    double x = 0, y = 0, time = 0;
    std::string drawn;
    // A world whose nodes' placements in three dimensions are asked (the facet `world`); empty: that case is unsupported.
    std::string world;
};

// Every case against the probe's subject: mtest's conformance cases `<subject>/design.<case>`.
void declare_design(const DesignProbe& probe, mlibs::cts::Against who = {}, std::source_location at = std::source_location::current());

// The participant's contract (the world plan §4, WO16): one suite over the three presets — a player's seat, a
// character's (`npc`: what it senses, agents alone) and a developer's edit claim — through the kernel alone: one
// identity, one decision, one book. A player and a character sit the same way and act through the same request; a
// person may not sit where only agents may; two do not share a seat; a developer's claim keeps another agent's
// write waiting and a person's takes it over; the seats and the claim are one book's, the three one book of facts;
// under the pace lockstep a step waits for every occupied seat; and the episode played again is the same bits.
inline constexpr std::string_view participant_contract = "meng.agent.participant@1";

struct ParticipantProbe {
    // A new subject that offers seats, in the same first state each time.
    std::function<std::unique_ptr<Subject>()> make;
    // Sent first by its owner (a world played); empty: none. And the same at the pace lockstep (empty: that case is
    // unsupported).
    std::string start, lockstep;
    // A player's seat and a character's (the `npc` preset: the view `senses`, agents alone).
    std::string player, npc;
    // From a seat (`{"$address":{}}` where the seat goes): an action, and the view seen from it. And a step of its time.
    std::string act, observe, step;
    // A place a developer claims (an address of the subject) and a write there.
    std::string developer, write;
    // The episode played again: answers `same`.
    std::string replay;
};

void declare_participant(const ParticipantProbe& probe, mlibs::cts::Against who = {}, std::source_location at = std::source_location::current());

// The suite's sample domain (the plan's K1): a poster of shapes on layers, each shape shown for a span of time and
// filled with a colour or a pattern (its assets) — every facet of meng.agent.design@1 in one small subject, so that a
// generic editor is developed against it before a real domain joins. Its source is one text, `poster.json`, written in
// one canonical form (the same state, the same bytes); its catalog writes it: `poster.set`, `poster.insert`,
// `poster.remove`, `poster.move`. A write to a shape reaches the shape's span and box (claim units).
class Poster final : public DesignSubject {
public:
    Poster();                           // its first state: two layers, three shapes
    ~Poster() override;
    Poster(const Poster&) = delete;
    Poster& operator=(const Poster&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "poster"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "meng.agent.cts.poster@1"; }
    [[nodiscard]] Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override;
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const Request& request, Answer& answer) override;

    [[nodiscard]] Facets facets() const noexcept override;
    [[nodiscard]] Sources* sources() noexcept override;
    [[nodiscard]] std::expected<std::vector<DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<Picture, std::string> preview(const PreviewAsk& ask) override;
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    [[nodiscard]] std::expected<std::vector<DesignBox>, std::string> boxes(std::string_view of, double time) override;
    [[nodiscard]] std::optional<Place> place_of(const Request& request) const override;
    [[nodiscard]] std::expected<std::unique_ptr<Design>, std::string> version(const std::map<std::string, std::string>& texts) override;
    [[nodiscard]] std::expected<std::vector<DesignAsset>, std::string> assets() override;

    // Its source as it is now: `poster.json`'s text.
    [[nodiscard]] std::string text() const;
    // The probe the suite runs it with.
    [[nodiscard]] static DesignProbe probe();

    struct State;

private:
    explicit Poster(std::unique_ptr<State> state);  // another state of it (`version`)
    std::unique_ptr<State> state_;
    std::unique_ptr<Sources> sources_;  // over the state, made when first asked
};

}  // namespace meng::agent::cts
