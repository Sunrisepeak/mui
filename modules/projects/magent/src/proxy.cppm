// meng.agent:proxy — a subject reached through a session, held here as if it were here: a program of its own (a
// service plugin), a workspace on another machine. What it does is asked in the kernel's own requests — each operation
// sent as it came, each facet of its design as `tree`, `props`, `time`, `preview`, `space`, `at`, `assets` — so a
// subject needs nothing more to be reached from elsewhere, and what reads a design here reads that one by the same code.
//
//     ProxySubject notes(session, {.name = "notes", .operations = catalog});
//     if (auto met = notes.meet(); !met) …            // it answers, and says what it is
//     notes.poll();                                   // at the owner's safe point: answers that came later, its state
//
// An answer is waited for within a frame's part (`within`) where it is asked; one that takes longer comes when it
// comes, at a later `poll`. A facet read by an editor cannot come later: it is waited for up to `reading`, kept while
// the subject's state is the same, and past the wait it is that facet's error.
export module meng.agent:proxy;

import std;
import mlibs.json;
import meng.agent.control;
import :design;
import :endpoint;
import :envelope;
import :subject;

export namespace meng::agent {

struct ProxyOptions {
    std::string name;            // the subject's name, there and here
    std::string interface_name;  // what its operations speak ("tables.service@1")
    // Its catalog (it outlives the proxy), whose operations are sent on; and its listing and guide, where it has them.
    std::span<const control::CatalogEntry> operations;
    std::string_view listing;
    control::Guide guide;
    std::chrono::milliseconds within{4};    // an operation's answer waited for where it is asked
    std::chrono::milliseconds reading{250};   // a facet's
    std::chrono::milliseconds every{250};     // how often its state is asked for
    // What its answers' text is to who reads them (openas §6.8: `"content":"service"` on each answer's data): written
    // by a program or a person elsewhere, read and never followed. Empty: said by none.
    std::string content;
    // Told as each operation's answer ends: how long it took, and whether it failed.
    std::function<void(std::string_view operation, double seconds, bool failed)> answered;
};

class ProxySubject : public DesignSubject {
public:
    // The session outlives it.
    ProxySubject(Session& session, ProxyOptions options);
    ~ProxySubject() override;
    ProxySubject(const ProxySubject&) = delete;
    ProxySubject& operator=(const ProxySubject&) = delete;

    // Asks who is there (`subjects`) and takes the subject's facets and state from the answer, waiting up to `wait`.
    // Error: no answer, or no subject of that name.
    [[nodiscard]] std::expected<void, std::string> meet(std::chrono::milliseconds wait);
    // Whether the last answer to `subjects` had the subject (none yet: not known).
    [[nodiscard]] std::optional<bool> here() const noexcept { return here_; }
    // The answers still owed: each ended with an error that says `why` (the session is gone).
    void drop(std::string_view why);
    // What was read of it is read again (its session begins anew).
    void forget();

    [[nodiscard]] std::string_view name() const noexcept override { return options_.name; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return options_.interface_name; }
    [[nodiscard]] Capabilities capabilities() const noexcept override { return capabilities_; }
    [[nodiscard]] std::span<const control::CatalogEntry> operations() const noexcept override { return options_.operations; }
    [[nodiscard]] std::string_view listing() const noexcept override { return options_.listing; }
    [[nodiscard]] control::Guide guide() const noexcept override { return options_.guide; }
    [[nodiscard]] std::uint64_t state_hash() const override { return state_; }
    void operate(std::string_view operation, const Request& request, Answer& answer) override;
    void poll() override;
    [[nodiscard]] Design* design() noexcept override { return designed_ ? this : nullptr; }

    // Its design's facets, asked there.
    [[nodiscard]] Facets facets() const noexcept override { return facets_; }
    [[nodiscard]] std::expected<std::vector<DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::expected<Picture, std::string> preview(const PreviewAsk& ask) override;
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    [[nodiscard]] std::expected<SourcePlace, std::string> source_of(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<DesignBox>, std::string> boxes(std::string_view of, double time) override;
    [[nodiscard]] std::expected<std::vector<DesignPlacement>, std::string> placements(std::string_view of, double time) override;
    [[nodiscard]] std::expected<DesignForm, std::string> form(std::string_view at, double time) override;
    [[nodiscard]] std::expected<std::vector<DesignAsset>, std::string> assets() override;

private:
    struct Asked;  // one request on its way: its records so far
    std::shared_ptr<Asked> send(std::string request);
    bool wait(const Asked& asked, std::chrono::milliseconds most);
    // A facet's answer (its data), kept while the state is the same. Error: the subject's, or none in time.
    [[nodiscard]] std::expected<std::shared_ptr<const mlibs::json::Document>, std::string> read(std::string request);
    void met(const mlibs::json::Node& said);
    void deliver();
    struct Owed;
    static void took(Owed& owed, const mlibs::json::Node& said);

    Session&     session_;
    ProxyOptions options_;
    Capabilities capabilities_{.observation = true, .control = true};
    Facets       facets_;
    bool         designed_ = false;
    std::optional<bool> here_;
    std::uint64_t state_ = 0, number_ = 0;
    std::vector<Owed> owed_;                       // the operations whose answers come later
    std::shared_ptr<Asked> state_asked_;
    std::chrono::steady_clock::time_point looked_{};
    struct Kept {
        std::uint64_t state = 0;
        std::chrono::steady_clock::time_point when{};
        std::shared_ptr<const mlibs::json::Document> data;
    };
    std::map<std::string, Kept, std::less<>> kept_;  // by the request
};

// A session served over a stream (a service's standard input and output): each line a request, its records a line each,
// in order, until the input ends; 0. A request whose answer comes later holds the next: its session is polled till then.
int serve(Session& session, std::istream& in, std::ostream& out);

}  // namespace meng::agent
