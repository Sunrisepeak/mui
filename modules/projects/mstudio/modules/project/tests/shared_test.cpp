// A project shared between two windows, each with a project of its own open (the plan 2026-12-21's CO1, its acceptance
// 19): an owner whose window is the authority, a participant whose window follows it over a relay and a wire that
// takes the network's time and can be cut. Edits of both at once meet by property; each sees where the other is and takes back its
// own; a change refused there is taken back here; the link cut, both go on, and what was made meanwhile is merged when
// it is back — or, where both changed one place, offered as a branch and merged by a person.
import std;
import mlibs.stats;
import mcpplibs.mtest;
import mcpplibs.os;
import openas;
import mlibs.crypto;
import mlibs.json;
import meng.agent;
import meng.agent.remote;
import omui.host.headless;
import mstudio.project;

using namespace mcpplibs::mtest;
using namespace std::chrono_literals;
namespace editors = mstudio::editors;
namespace remote = meng::agent::remote;
namespace fs = std::filesystem;
namespace net = mcpplibs::os::net;

namespace {

constexpr std::string_view bounce = R"json({
  "version": 1,
  "size": [240, 160],
  "background": "#ffffff",
  "objects": [
    { "id": "ball", "shape": { "circle": 20 }, "fill": "#ff6600", "at": [40, 80] },
    { "id": "ground", "shape": { "rect": [200, 4] }, "fill": "#223344", "at": [120, 140] }
  ],
  "program": { "do": "move_to", "object": "ball", "to": [200, 80], "duration": 1 }
})json";

// A window on a project, headless.
struct Window {
    fs::path directory;
    std::unique_ptr<mstudio::Project> project;
    std::optional<omui::Headless> headless;
    std::vector<std::string> told;

    explicit Window(fs::path at, std::optional<editors::Following::Options> follows = std::nullopt, std::optional<openas::Actor> person = std::nullopt) : directory(std::move(at)) {
        fs::create_directories(directory);
        if (follows) follows->told = [this](std::string_view what) { told.emplace_back(what); };
        auto opened = mstudio::Project::open({.directory = directory, .domains = {mstudio::animation()}, .follows = std::move(follows), .person = person});
        expect(fatal(opened.has_value())) << (opened ? "" : opened.error());
        project = std::move(*opened);
        omui::HeadlessOptions options;
        options.size = {900, 600};
        headless.emplace(options);
        project->attach(headless->runtime());
        headless->mount("main", editors::window(project->studio()));
    }
    ~Window() {
        if (project) project->detach(headless->runtime());
    }
    editors::Studio::Reply ask(std::string_view request) { return project->studio().ask(request); }
    std::map<std::string, std::string> texts() { return project->history().sources()->texts(); }
    std::string text() { return texts().at("document/bounce.animation.xdef.json"); }
    std::string said() const {
        std::string out;
        for (const std::string& each : told) out += each + "\n";
        return out;
    }
};

// Both windows' frames, until something holds.
bool until(std::initializer_list<Window*> windows, const std::function<bool()>& holds, std::chrono::seconds most = 20s) {
    for (const auto end = std::chrono::steady_clock::now() + most; std::chrono::steady_clock::now() < end; std::this_thread::sleep_for(1ms)) {
        for (Window* each : windows)
            if (each->headless) (void)each->headless->advance(omui::seconds(1.0 / 120));
        if (holds()) return true;
    }
    return false;
}

// The network between them, emulated: what goes through is there `delay` later, each way, however much is on its way;
// cut, every connection through it is dropped and none is made until it is put back.
class Wire {
public:
    Wire() {
        auto listening = net::listen({net::address::loopback_v4(), 0});
        expect(fatal(listening.has_value()));
        listener_ = std::move(*listening);
        at_ = *net::local(listener_);
    }
    ~Wire() {
        accepting_.request_stop();
        if (accepting_.joinable()) accepting_.join();
        drop();
    }
    [[nodiscard]] net::endpoint at() const { return at_; }
    void put(net::endpoint to) {
        open_ = true;
        if (accepting_.joinable()) return;
        accepting_ = std::jthread([this, to](std::stop_token stop) {
            while (!stop.stop_requested()) {
                auto accepted = listener_.accept_for(20ms);
                if (!accepted || !*accepted) continue;
                if (!open_) {
                    (**accepted).shutdown();
                    continue;
                }
                auto far = net::connect(to);
                if (!far) continue;
                auto pair = std::make_shared<Pair>();
                pair->near = std::move(**accepted);
                pair->far = std::move(*far);
                for (const auto [from, to_side, way] : {std::tuple{&pair->near, &pair->far, &pair->up}, std::tuple{&pair->far, &pair->near, &pair->down}}) {
                    way->reading = std::jthread([this, from, way] { read(*from, *way); });
                    way->writing = std::jthread([to_side, way] { write(*to_side, *way); });
                }
                const std::scoped_lock lock(mutex_);
                pairs_.push_back(std::move(pair));
            }
        });
    }
    void cut() {
        open_ = false;
        drop();
    }
    std::atomic<std::chrono::milliseconds> delay{5ms};

private:
    using Bytes = std::remove_cvref_t<decltype(**std::declval<mcpplibs::os::ipc::connection&>().read_for(1ms))>;
    struct Way {
        std::mutex mutex;
        std::condition_variable changed;
        std::deque<std::pair<std::chrono::steady_clock::time_point, Bytes>> under_way;
        bool ended = false;
        std::jthread reading, writing;
        void end() {
            const std::scoped_lock lock(mutex);
            ended = true;
            changed.notify_all();
        }
    };
    struct Pair {
        mcpplibs::os::ipc::connection near, far;
        Way up, down;
    };
    void read(mcpplibs::os::ipc::connection& from, Way& way) const {
        for (;;) {
            auto got = from.read_for(2ms);
            const std::unique_lock lock(way.mutex);
            if (way.ended) return;
            if (got && !*got) continue;
            if (!got || (*got)->empty()) {
                way.ended = true;
                return way.changed.notify_all();
            }
            way.under_way.emplace_back(std::chrono::steady_clock::now() + delay.load(), std::move(**got));
            way.changed.notify_all();
        }
    }
    static void write(mcpplibs::os::ipc::connection& to, Way& way) {
        for (std::unique_lock lock(way.mutex);;) {
            way.changed.wait(lock, [&] { return way.ended || !way.under_way.empty(); });
            if (way.under_way.empty()) break;
            const auto when = way.under_way.front().first;
            if (std::chrono::steady_clock::now() < when) {
                way.changed.wait_until(lock, when);
                continue;
            }
            const Bytes bytes = std::move(way.under_way.front().second);
            way.under_way.pop_front();
            lock.unlock();
            if (!to.write(bytes)) break;
            lock.lock();
        }
        to.shutdown_write();
    }
    void drop() {
        std::vector<std::shared_ptr<Pair>> pairs;
        {
            const std::scoped_lock lock(mutex_);
            pairs.swap(pairs_);
        }
        for (const auto& pair : pairs) {
            pair->near.shutdown();
            pair->far.shutdown();
            pair->up.end();
            pair->down.end();
        }
    }
    net::endpoint at_{};
    std::atomic<bool> open_{false};
    mcpplibs::os::ipc::listener listener_;
    std::mutex mutex_;
    std::vector<std::shared_ptr<Pair>> pairs_;
    std::jthread accepting_;
};

std::uint16_t free_port() {
    auto taken = net::loopback_listener::listen(0);
    expect(fatal(taken.has_value()));
    return taken->port();
}

struct Shared {
    fs::path root;
    Wire wire;
    std::unique_ptr<remote::Relay> relay;  // what the wire carries goes through one: it sees every message
    std::atomic<bool> clear{false};        // whether anything readable was among them
    mlibs::crypto::SigningKey key = mlibs::crypto::SigningKey::generate();
    std::unique_ptr<Window> owner, ben;
    remote::Invited invited;

    explicit Shared(std::string_view name, std::string_view grant = "person:ben=reversible@*") : root(temp_dir() / std::string(name)) {
        std::error_code error;
        fs::remove_all(root, error);
        fs::create_directories(root / "owner");
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "owner" / "bounce.animation.xdef.json", bounce).has_value()));
        owner = std::make_unique<Window>(root / "owner", std::nullopt, openas::Actor{openas::Kind::person, "owner", {}});
        auto authority = owner->project->share({.address = wire.at().to_string()});
        expect(fatal(authority.has_value())) << (authority ? "" : authority.error());
        auto carrying = remote::Relay::start({.to = (*authority)->local(), .seen = [this](std::string_view message) {
                                                  if (message.contains("bounce") || message.contains("\"op\"")) clear = true;
                                              }});
        expect(fatal(carrying.has_value()));
        relay = std::move(*carrying);
        wire.put(relay->local());
        const auto granted = openas::parse_grant(grant);
        expect(fatal(granted.has_value())) << grant;
        auto made = (*authority)->invite(*granted);
        expect(fatal(made.has_value()));
        invited = std::move(*made);
        join();
    }
    [[nodiscard]] editors::Following::Options options() const {
        return {.invitation = invited.invitation, .code = invited.code, .identity = std::move(*mlibs::crypto::SigningKey::from_seed(key.seed().view())), .kept = {}, .told = {}};
    }
    void join() { ben = std::make_unique<Window>(root / "ben", options()); }
    [[nodiscard]] editors::Following::Link link() const { return ben->project->following()->link(); }
    bool runs(const std::function<bool()>& holds, std::chrono::seconds most = 20s) { return until({owner.get(), ben.get()}, holds, most); }
    bool here() {
        return runs([&] { return link().state == editors::Following::State::here; });
    }
    bool same() {
        return runs([&] { return link().waiting == 0 && owner->texts() == ben->texts(); });
    }
};

// A project is shared from a window: a page takes no connections, and has no loopback to listen on.
const capability connections{"connections taken", {.test = [] { return !mcpplibs::os::is_emscripten; }}};

}  // namespace

UTest cases{"mstudio.project.shared", connections, [] {
    "two windows on one project: what is there is here, edits of both at once meet, each sees where the other is, takes back its own; the network carries ciphertext"_test = [] {
        Shared shared("shared-edit");
        expect(fatal(shared.here())) << shared.link().why << shared.ben->said();
        Window &owner = *shared.owner, &ben = *shared.ben;
        expect(ben.text() == owner.text() && ben.project->studio().person() == "person:ben");
        const std::string began = owner.text();

        // At once, two properties of one object: both, on both sides.
        expect(ben.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done);
        expect(ben.text().contains("#2266ff")) << "here the moment it is asked";
        expect(owner.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"at","value":[60,80]})").done);
        expect(shared.same()) << ben.text() << owner.text();
        expect(owner.text().contains("#2266ff") && ben.text().contains("60, 80")) << ben.text();

        // Who did what, on both sides: the fact there is ben's, signed by the key he joined with.
        const auto facts = owner.project->workbench().governance().facts->read({.subject = "document", .limit = 50, .actor = "person:ben"});
        expect(fatal(facts.size() == 1u));
        expect(remote::verify(facts.front()).has_value() && *remote::verify(facts.front()) == shared.key.public_key());

        // Where each is.
        expect(owner.ask(R"({"op":"select","subject":"document","at":["bounce/objects/ground"]})").done);
        expect(ben.ask(R"({"op":"select","subject":"document","at":["bounce/objects/ball"]})").done);
        const auto marked = [](Window& at, std::string_view who, std::string_view address) {
            return std::ranges::any_of(at.project->studio().presence.peek(), [&](const auto& mark) { return mark.participant == who && mark.address == address; });
        };
        expect(shared.runs([&] { return marked(ben, "person:owner", "bounce/objects/ground") && marked(owner, "person:ben", "bounce/objects/ball"); }));
        // A place held there is held here: this window's write waits, saying who has it.
        expect(owner.ask(R"({"op":"claim","at":"document/bounce/objects/ground","property":"fill","seconds":60})").done);
        expect(shared.runs([&] {
            const auto held = ben.project->workbench().governance().claims->held(ben.headless->runtime().now().count());
            return std::ranges::any_of(held, [](const auto& claim) { return claim.part == "document/bounce/objects/ground" && claim.actor == "person:owner"; });
        }));

        // Each takes back its own (what it selected is no change: nothing of it is in a history): ben's colour, the
        // owner's place kept.
        expect(ben.ask(R"({"op":"undo"})").done);
        expect(shared.same());
        expect(owner.text().contains("#ff6600") && owner.text().contains("60, 80")) << owner.text() << ben.said();
        expect(owner.ask(R"({"op":"undo"})").done);
        expect(shared.same());
        expect(ben.text() == began) << ben.text();
        expect(!shared.clear.load()) << "nothing readable went over the network";
        expect(shared.runs([&] { return shared.link().round_trip.has_value(); }));
        // As an agent asks it, on either side.
        const std::string there = ben.ask(R"({"op":"workbench.shared"})").data, host = owner.ask(R"({"op":"workbench.shared"})").data;
        expect(there.contains(R"("role":"participant")") && there.contains(R"("state":"here")") && there.contains(R"("as":"person:ben")")) << there;
        expect(host.contains(R"("role":"authority")") && host.contains(R"("participants":1)")) << host;
    };

    "a change the authority refuses is taken back here, saying why; a large document goes over whole"_test = [] {
        Shared shared("shared-refused", "person:ben=reversible@sources,project.history,workbench.*,document.set");
        expect(fatal(shared.here())) << shared.link().why << shared.ben->said();
        Window &owner = *shared.owner, &ben = *shared.ben;
        const std::string began = owner.text();
        const auto asked = ben.ask(R"({"op":"document.remove","node":"bounce/objects/ground"})");
        expect(asked.done && !ben.text().contains("\"ground\"")) << "asked here: " << asked.code << asked.text;
        expect(shared.runs([&] { return ben.text() == began; })) << ben.text();
        expect(owner.text() == began && !shared.link().why.empty()) << shared.link().why;

        // Past what one message of the channel holds.
        std::string wide = began;
        std::string many, wave = "M0 0";
        for (int step = 1; step < 60; ++step) wave += std::format(" L{} {}", step, step % 7);
        for (int index = 0; index < 200; ++index) many += std::format(R"({{ "id": "wave-{}", "shape": {{ "path": "{}" }}, "fill": "#112233", "at": [{}, {}] }}, )", index, wave, index, index % 160);
        wide.insert(wide.find("{ \"id\": \"ball\""), many);
        const auto put = owner.ask(std::format(R"({{"op":"project.edit","texts":{{"document/bounce.animation.xdef.json":{}}}}})", meng::agent::json_text(wide)));
        expect(put.done) << put.code << put.text;
        expect(shared.runs([&] { return ben.text() == owner.text(); })) << ben.text().size();
        expect(ben.text().size() > 65536u);
    };

    "a file a document names comes with it: a character's glTF is there before the document that shows it, and the picture is the same"_test = [] {
        Shared shared("shared-files");
        expect(fatal(shared.here())) << shared.link().why;
        Window &owner = *shared.owner, &ben = *shared.ben;
        const fs::path examples = fs::path(__FILE__).parent_path().parent_path().parent_path().parent_path().parent_path() / "hanim" / "apps" / "hanim" / "examples";
        expect(fatal(fs::exists(examples / "mannequin.glb"))) << examples.string();
        fs::copy_file(examples / "mannequin.glb", owner.directory / "mannequin.glb");
        const std::string text = mcpplibs::os::fs::read(examples / "character-reach.animation.xdef.json").value_or("");
        const auto put = owner.ask(std::format(R"({{"op":"project.edit","texts":{{"document/character-reach.animation.xdef.json":{}}}}})", meng::agent::json_text(text)));
        expect(fatal(put.done)) << put.text;
        expect(fatal(shared.same())) << ben.said();
        expect(mcpplibs::os::fs::read(ben.directory / "mannequin.glb").value_or("") == mcpplibs::os::fs::read(examples / "mannequin.glb").value_or("none"));
        const auto picture = [](Window& at) { return at.project->studio().picture("character-reach", 1.5, 1.0); };
        const auto here = picture(ben), there = picture(owner);
        expect(fatal(here.has_value() && there.has_value())) << (here ? "" : here.error());
        expect(std::ranges::equal(std::as_bytes((*here)->pixels()), std::as_bytes((*there)->pixels())));
        // Nothing but what a document names is given.
        expect(!ben.ask(R"({"op":"sources","subject":"document","file":"../owner/bounce.animation.xdef.json"})").done);
    };

    "a key revoked stays revoked when the project is closed and shared again"_test = [] {
        const fs::path root = temp_dir() / "shared-trust";
        std::error_code error;
        fs::remove_all(root, error);
        fs::create_directories(root);
        expect(fatal(mcpplibs::os::fs::write_atomic(root / "bounce.animation.xdef.json", bounce).has_value()));
        const auto authority = mlibs::crypto::SigningKey::generate(), ben = mlibs::crypto::SigningKey::generate();
        std::optional<remote::Invited> invited;
        // The project shared, ben joining on his invitation where it listens now: admitted, or why not.
        const auto joined = [&](Window& owner) -> std::string {
            auto joining = remote::Joining::join(invited->invitation, ben, invited->code);
            if (!joining) return joining.error();
            std::string said = "nothing";
            (void)until({&owner}, [&] {
                auto made = joining->poll();
                if (!made) said = made.error();
                else if (*made) said = "admitted";
                else return false;
                return true;
            });
            return said;
        };
        const std::uint16_t port = free_port();
        const auto shared = [&](Window& owner) {
            auto started = owner.project->share({.identity = std::move(*mlibs::crypto::SigningKey::from_seed(authority.seed().view())), .at = {net::address::loopback_v4(), port}});
            expect(fatal(started.has_value())) << (started ? "" : started.error());
            return *started;
        };
        {
            Window owner(root);
            remote::Authority* here = shared(owner);
            auto made = here->invite(*openas::parse_grant("person:ben=reversible@*"));
            expect(fatal(made.has_value()));
            invited = std::move(*made);
            expect(joined(owner) == "admitted");
            expect(owner.ask(std::format(R"({{"op":"authority.revoke","key":"{}"}})", ben.public_key().hex())).done);
            expect(joined(owner).contains("refused"));
        }
        Window again(root);
        (void)shared(again);
        const std::string said = joined(again);
        expect(said.contains("refused")) << said;
    };

    "an invitation is to one project: another of the same person's, shared at the same address, does not take it; the copies have names of their own"_test = [] {
        const fs::path root = temp_dir() / "shared-two";
        std::error_code error;
        fs::remove_all(root, error);
        for (const std::string_view name : {"first", "second"}) {
            fs::create_directories(root / name);
            expect(fatal(mcpplibs::os::fs::write_atomic(root / name / "bounce.animation.xdef.json", bounce).has_value()));
        }
        // One key, as one person's: it signs for both.
        const auto key = mlibs::crypto::SigningKey::generate(), ben = mlibs::crypto::SigningKey::generate();
        const std::uint16_t port = free_port();
        const auto invited_to = [&](Window& owner) {
            auto started = owner.project->share({.identity = std::move(*mlibs::crypto::SigningKey::from_seed(key.seed().view())), .at = {net::address::loopback_v4(), port}});
            expect(fatal(started.has_value())) << (started ? "" : started.error());
            auto made = (*started)->invite(*openas::parse_grant("person:ben=reversible@*"));
            expect(fatal(made.has_value()));
            return std::move(*made);
        };
        std::optional<remote::Invited> first, again;
        {
            Window owner(root / "first");
            first = invited_to(owner);
        }
        {
            Window owner(root / "second");
            const remote::Invited second = invited_to(owner);
            expect(second.invitation.copy_name() != first->invitation.copy_name());
            auto joining = remote::Joining::join(first->invitation, ben, first->code);
            expect(fatal(joining.has_value())) << (joining ? "" : joining.error());
            std::string said;
            (void)until({&owner}, [&] {
                auto made = joining->poll();
                said = !made ? made.error() : *made ? std::string("admitted") : std::string();
                return !said.empty();
            });
            expect(said.contains("another workspace")) << said;
        }
        Window owner(root / "first");  // the first again: the same workspace, so the same copy of it
        again = invited_to(owner);
        expect(eq(again->invitation.copy_name(), first->invitation.copy_name()));
    };

    "a directory that holds a project of one's own is not made a copy of another's: nothing joined, not a byte of it changed"_test = [] {
        Shared shared("shared-own");
        expect(fatal(shared.here())) << shared.link().why;
        const fs::path mine = shared.root / "mine";
        fs::create_directories(mine);
        const std::string kept = std::regex_replace(std::string(bounce), std::regex("#ff6600"), "#00aa55");
        expect(fatal(mcpplibs::os::fs::write_atomic(mine / "mine.animation.xdef.json", kept).has_value()));
        Window own(mine, shared.options());
        expect(until({shared.owner.get(), &own}, [&] { return own.project->following()->link().state == editors::Following::State::refused; })) << own.said();
        expect(own.project->following()->link().why.contains("a project of its own")) << own.project->following()->link().why;
        expect(mcpplibs::os::fs::read(mine / "mine.animation.xdef.json").value_or("") == kept);
        expect(!fs::exists(mine / "bounce.animation.xdef.json") && !own.texts().contains("document/bounce.animation.xdef.json"));
    };

    "how long a change takes to be the other's: over a link of 40 ms there and back, from the answer here to the text there"_test = [] {
        Shared shared("shared-time");
        expect(fatal(shared.here())) << shared.link().why;
        shared.wire.delay = 20ms;
        const auto timed = [&](Window& from, Window& to, int turn) {
            const std::string colour = std::format("#00{:04x}", 0x1000 + turn);
            const auto began = std::chrono::steady_clock::now();
            expect(from.ask(std::format(R"({{"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"{}"}})", colour)).done);
            expect(shared.runs([&] { return to.text().contains(colour); })) << colour;
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        };
        std::vector<double> there, back;
        for (int turn = 0; turn < 40; ++turn) {
            there.push_back(timed(*shared.ben, *shared.owner, 2 * turn));
            back.push_back(timed(*shared.owner, *shared.ben, 2 * turn + 1));
        }
        metric("a participant's change at the authority, p50", mlibs::stats::quantile_of(there, 0.5), "ms");
        metric("a participant's change at the authority, p99", mlibs::stats::quantile_of(there, 0.99), "ms");
        metric("the authority's change at a participant, p50", mlibs::stats::quantile_of(back, 0.5), "ms");
        metric("the authority's change at a participant, p99", mlibs::stats::quantile_of(back, 0.99), "ms");
        expect(shared.same());
    };

    "the link cut, both go on; back, what was made here meanwhile is merged with what changed there — and where both changed one place, offered as a branch the owner merges"_test = [] {
        Shared shared("shared-away");
        expect(fatal(shared.here())) << shared.link().why << shared.ben->said();
        Window &owner = *shared.owner, &ben = *shared.ben;
        shared.wire.cut();
        expect(shared.runs([&] { return shared.link().state == editors::Following::State::away; }));
        expect(ben.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#2266ff"})").done) << "the work goes on";
        expect(owner.ask(R"({"op":"document.set","node":"bounce/objects/ground","property":"fill","value":"#00aa55"})").done);
        shared.wire.put(shared.relay->local());
        expect(fatal(shared.here())) << shared.link().why;
        expect(shared.same());
        expect(owner.text().contains("#2266ff") && owner.text().contains("#00aa55")) << owner.text();
        expect(shared.link().offered.empty()) << shared.link().offered;

        // Both change the ball's colour; ben's window closes while it is away, and opens again.
        shared.wire.cut();
        expect(shared.runs([&] { return shared.link().state == editors::Following::State::away; }));
        expect(ben.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#111111"})").done);
        expect(ben.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"at","value":[44,80]})").done);
        shared.ben.reset();
        expect(owner.ask(R"({"op":"document.set","node":"bounce/objects/ball","property":"fill","value":"#eeeeee"})").done);
        shared.wire.put(shared.relay->local());
        shared.join();
        expect(fatal(shared.here())) << shared.link().why;
        expect(shared.link().offered.starts_with("offline/person-ben/")) << shared.ben->said();
        expect(shared.same());
        expect(owner.text().contains("#eeeeee") && !owner.text().contains("44, 80")) << "as it is there until a person merges";
        // The owner merges it: the place both changed named with its ways out, theirs taken, the rest merged.
        const auto merge = std::format(R"({{"op":"project.history.merge","from":"{}"}})", shared.link().offered);
        const auto apart = owner.ask(merge);
        expect(!apart.done && apart.code == "conflict" && apart.text.contains("bounce/objects/ball")) << apart.code << apart.text;
        const auto ways = mlibs::json::Document::parse(apart.next, "next");
        expect(fatal(ways.has_value() && ways->root().size() >= 2u)) << apart.next;
        expect(owner.ask(ways->root().items().front()["request"].dump()).done) << ways->root().items().front()["request"].dump();
        const auto merged = owner.ask(merge);
        expect(merged.done) << merged.code << merged.text;
        expect(owner.text().contains("#111111") && owner.text().contains("44, 80")) << owner.text();
        expect(shared.same());
    };
}};
