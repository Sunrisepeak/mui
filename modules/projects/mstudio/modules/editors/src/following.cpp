// mstudio.editors: a workbench that follows the project an authority shares (editors.cppm's `Following`; the plan
// 2026-12-21's CO1).
//
// The one state is the authority's. This side keeps `agreed`, its texts as last taken, and `under_way`, what was asked
// of it and is not answered; what is shown is always the first with the second over it. What is asked here is applied
// here at once and sent on, the same request; the authority decides it, keeps it, signs it into its book. Texts taken
// are those it had when it answered, every request sent before them in them, so putting those still under way over
// them again gives what it will have.
module mstudio.editors;

import std;
import openas;
import meng.agent;
import meng.agent.remote;
import mlibs.base64;
import mlibs.hash;
import mlibs.json;
import mlibs.log;
import mcpplibs.os;

namespace mstudio::editors {

namespace {

namespace agent = meng::agent;
namespace remote = meng::agent::remote;
using agent::json_text;
using Texts = std::map<std::string, std::string>;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr auto looked = 250ms;            // how often the others' places are looked at
constexpr auto settled = 200ms;           // after this window's own edits: what is here held against what is there
constexpr auto least_wait = 500ms, most_wait = 30000ms;  // between two tries to come back
constexpr double held_for = 1.5;          // a claim of another's, held here until it is looked at again (seconds)

std::string_view domain_of(std::string_view path) { return path.substr(0, path.find('/')); }
std::string short_of(const std::string& actor) {
    const auto read = openas::parse(actor);
    return read ? openas::short_form(*read) : actor;
}

// The session as the subjects reached through it see it, whichever one it is now — and none while the window is away.
struct Line final : agent::Session {
    std::unique_ptr<remote::RemoteSession> session;
    void request(std::string_view line, const agent::Reply& reply) override {
        if (session && session->lost().empty()) return session->request(line, reply);
        if (!reply) return;
        reply(R"({"kind":"error","code":"unavailable","text":"the project's authority is not reached now: what is asked of it waits until it is"})");
        reply(R"({"kind":"result","exitCode":1})");
    }
    void poll() override {
        if (session) session->poll();
    }
};

// An answer gathered until its result.
struct Gathered {
    bool done = false;
    std::string code, text;
    std::optional<mlibs::json::Document> data;
};

}  // namespace

struct Following::Impl {
    Studio& studio;
    ProjectHistory& project;
    Options options;
    Line line;
    std::optional<remote::Joining> joining;
    std::unique_ptr<agent::ProxySubject> history, authority;
    State state = State::joining;
    std::string as, why, offered;
    // The authority's texts as last taken, whole (those of domains this window has not among them), the commit the project
    // stands on, and the domains it serves; `met`: there were some.
    Texts agreed;
    std::string head;
    // Those last shown here, with the commit they stood on: what was made here since is what differs from them. The same
    // as `agreed`, but while the files its texts name are on their way.
    Texts shown;
    std::string shown_head;
    std::map<std::string, std::string> files, held;  // those files by hash, and the ones brought here
    std::set<std::string> coming;
    std::set<std::string, std::less<>> theirs;
    bool met = false;
    // This window's facts read so far, and its writes asked of the authority and not answered.
    std::uint64_t facts = 0, number = 0;
    struct Asked {
        std::uint64_t number;
        std::string line;
    };
    std::deque<Asked> under_way;
    bool taking = false, again = false;
    std::optional<Clock::time_point> check;  // when what is here is held against what is there
    // Coming back.
    Clock::time_point retry{};
    std::chrono::milliseconds wait = least_wait;
    // The others' places.
    Clock::time_point look{};
    bool looking = false;
    std::vector<std::string> selection;
    std::map<std::string, double, std::less<>> claims;  // this window's claims told, by part and property: until when
    std::set<std::string, std::less<>> others;          // the other participants, in their short form
    std::uint64_t agreement = 0, kept = 0;              // which `agreed` this is, and which `options.kept` holds
    Clock::time_point keeping{};                        // when it may be written again
    std::shared_ptr<int> alive = std::make_shared<int>(0);

    Impl(Studio& of, ProjectHistory& over, Options with) : studio(of), project(over), options(std::move(with)) {}

    void say(std::string_view what) const {
        mlibs::log::log(mlibs::log::Level::info, "studio.following", what, std::source_location::current());
        if (options.told) options.told(what);
    }
    [[nodiscard]] const Governance& rule() const { return studio.workbench().governance(); }

    // A request of the authority, its answer gathered and given once — unless this is gone, or the session is another.
    void ask(std::string request, std::function<void(const Gathered&)> then) {
        const auto gathered = std::make_shared<Gathered>();
        line.request(request, [gathered, then = std::move(then), still = std::weak_ptr<int>(alive), of = line.session.get(), this](std::string_view record) {
            auto parsed = mlibs::json::Document::parse(record, "record");
            if (!parsed) return;
            const auto root = parsed->root();
            const auto kind = root["kind"].text().value_or("");
            if (kind == "data" && !gathered->data) {
                if (auto data = mlibs::json::Document::parse(root["data"].dump(), "data")) gathered->data = std::move(*data);
            } else if (kind == "error") {
                gathered->code = root["code"].text().value_or("");
                gathered->text = root["text"].text().value_or("");
            } else if (kind == "result") {
                gathered->done = root["exitCode"].integer() == 0;
                if (!still.expired() && line.session.get() == of) then(*gathered);
            }
        });
    }

    // --- the texts ---

    // Every text of the project as it is here: the domains this window serves as they are, the others' as last shown.
    [[nodiscard]] Texts here() const {
        const auto domains = project.domains();
        Texts out;
        for (auto& [path, text] : project.sources()->texts())
            if (theirs.contains(domain_of(path))) out.emplace(path, std::move(text));
        for (const auto& [path, text] : shown)
            if (!domains.contains(domain_of(path))) out.emplace(path, text);
        return out;
    }
    // What is agreed shown, once the files it names are here: those that are not are asked for first.
    void show() {
        const auto domains = project.domains();
        const auto here_already = project.sources()->files();
        for (const auto& [name, hash] : files) {
            if (!domains.contains(domain_of(name)) || coming.contains(name)) continue;
            if (const auto one = held.find(name); one != held.end() && one->second == hash) continue;
            if (const auto one = here_already.find(name); one != here_already.end() && one->second == hash) continue;
            coming.insert(name);
            ask(std::format(R"({{"op":"sources","subject":"project","file":{}}})", json_text(name)), [this, name, hash](const Gathered& answered) {
                const auto bytes = answered.data ? mlibs::base64::decode(answered.data->root()["base64"].text().value_or("")) : std::expected<std::vector<std::uint8_t>, std::string>(std::unexpected(answered.text));
                std::string why = bytes ? std::string() : bytes.error();
                if (bytes && "sha256:" + mlibs::hash::sha256_hex(std::string_view(reinterpret_cast<const char*>(bytes->data()), bytes->size())) != hash) why = "it is not the file it was said to be";
                if (why.empty())
                    if (auto kept_here = project.sources()->bring_file(name, {reinterpret_cast<const char*>(bytes->data()), bytes->size()}); !kept_here) why = kept_here.error();
                if (!why.empty()) say(std::format("a file of the project did not come: {}: {}", name, why));
                held.insert_or_assign(name, hash);  // asked for once; what names it says what is missing
                coming.erase(name);
                if (coming.empty()) show();
            });
        }
        if (coming.empty()) put(agreed);
    }
    // These made what is here (of the domains it serves), what is under way put over them again. It is the authority's
    // state taken, not a change of this window's: on no record here, and nothing `undo` takes back.
    void put(const Texts& texts) {
        const auto domains = project.domains();
        Texts wanted;
        for (auto& [path, text] : project.sources()->texts())
            if (!theirs.contains(domain_of(path))) wanted.emplace(path, std::move(text));  // this window's own
        for (const auto& [path, text] : texts)
            if (domains.contains(domain_of(path))) wanted.emplace(path, text);
        if (const auto put = project.sources()->apply(wanted, agent::Sources::Reason::switch_to); !put) say(std::format("what the authority has cannot be shown here: {}", put.error()));
        if (!under_way.empty()) {
            agent::SubjectSession quiet(studio.subjects(), {.actor = openas::parse(as).value_or(openas::Actor{openas::Kind::person, "you", {}})});
            for (const Asked& one : under_way) quiet.request(one.line, [](std::string_view) {});
        }
        shown = texts;
        shown_head = head;
        ++agreement;
        studio.refresh();
    }
    // What the authority answered, as `known` left it out: `agreed` made that.
    [[nodiscard]] std::expected<Texts, std::string> taken(const mlibs::json::Node& data) {
        auto changes = agent::read_source_changes(data["texts"]);
        if (!changes) return std::unexpected(changes.error());
        for (const auto& path : data["gone"].items()) changes->insert_or_assign(path.text().value_or(""), std::nullopt);
        files.clear();
        for (const auto& [name, hash] : data["files"].members()) files.emplace(name, hash.text().value_or(""));
        return agent::with_changes(agreed, *changes);
    }
    // The hash of each text agreed, as a request says what it has.
    [[nodiscard]] std::string known() const {
        std::string out;
        for (const auto& [path, text] : agreed) out += std::format("{}{}:\"{}\"", out.empty() ? "" : ",", json_text(path), agent::source_hash(text));
        return std::format("{{{}}}", out);
    }
    [[nodiscard]] std::string texts_request() const { return std::format(R"({{"op":"sources","subject":"project","known":{}}})", known()); }
    void agree(Texts texts) {
        agreed = std::move(texts);
    }
    // The authority's texts taken: one asking at a time, asked again when something changed meanwhile.
    void take() {
        if (taking) return void(again = true);
        taking = true;
        check.reset();
        ask(texts_request(), [this](const Gathered& answered) {
            taking = false;
            auto texts = answered.data ? taken(answered.data->root()) : std::expected<Texts, std::string>(std::unexpected(answered.text));
            if (!texts) say(std::format("the project's texts could not be read: {}", texts.error()));
            else {
                agree(std::move(*texts));
                if (!under_way.empty() || here() != agreed) show();
            }
            if (std::exchange(again, false)) take();
        });
    }

    // --- joining, and coming back ---

    void begin() {
        auto begun = remote::Joining::join(options.invitation, options.identity, options.code, options.opens);
        if (!begun) return refused(begun.error());
        joining.emplace(std::move(*begun));
    }
    // A refusal can come from an answer the session is giving at this moment: it is destroyed at the next step, out of that.
    std::unique_ptr<remote::RemoteSession> given_up;
    void refused(std::string reason) {
        joining.reset();
        if (line.session) given_up = std::move(line.session);
        state = State::refused;
        why = std::move(reason);
        say(why);
        studio.refresh();
    }
    void away(std::string reason) {
        joining.reset();
        line.session.reset();
        for (agent::ProxySubject* each : {history.get(), authority.get()})
            if (each) each->drop(reason);
        coming.clear();
        under_way.clear();  // whether it had them is not known; what they made is here, and is merged when it is reached again
        taking = again = looking = false;
        check.reset();
        claims.clear();
        selection.clear();
        if (state != State::away) {
            say(std::format("away from the project's authority: {}", reason));
            wait = least_wait;
        } else {
            wait = std::min(wait * 2, most_wait);
        }
        state = State::away;
        why = std::move(reason);
        retry = Clock::now() + wait;
        studio.refresh();
    }
    // Admitted: who else is here, where the project stands, and its texts — then what was made here meanwhile.
    void meet() {
        as = openas::format(line.session->actor());
        if (!history) {
            const auto reached = [this](std::string name, std::string interface_name, std::span<const agent::control::CatalogEntry> operations, std::string_view listing,
                                        agent::control::Guide guide) {
                auto made = std::make_unique<agent::ProxySubject>(line, agent::ProxyOptions{.name = std::move(name), .interface_name = std::move(interface_name), .operations = operations,
                                                                                            .listing = listing, .guide = guide, .every = std::chrono::milliseconds(2000), .content = {},
                                                                                            .answered = {}});
                studio.add_subject(made.get());
                return made;
            };
            history = reached("project", "mstudio.project.history@1", project_catalog::catalog, project_catalog::listing, project_catalog::guide);
            authority = reached("authority", "meng.agent.authority@1", remote::catalog::catalog, remote::catalog::listing, remote::catalog::guide);
        }
        ask(R"({"op":"subjects"})", [this](const Gathered& answered) {
            theirs.clear();
            if (!answered.data) return;
            for (const auto& subject : answered.data->root()["subjects"].items()) {
                const auto facets = subject["design"]["facets"].items();
                const auto has = [&](std::string_view facet) { return std::ranges::any_of(facets, [&](const auto& each) { return each.text() == facet; }); };
                if (has("sources") && has("structure")) theirs.insert(subject["name"].text().value_or(""));
            }
        });
        stand();
        ask(texts_request(), [this](const Gathered& answered) {
            auto texts = answered.data ? taken(answered.data->root()) : std::expected<Texts, std::string>(std::unexpected(answered.text));
            if (!texts) return refused(std::format("the project cannot be read as {}: {}", as, texts.error()));
            come_back(std::move(*texts));
        });
    }
    // The commit the project stands on: what edits made while away are offered at.
    void stand() {
        ask(R"({"op":"project.history","limit":1})", [this](const Gathered& answered) {
            if (!answered.data) return;
            head = answered.data->root()["log"].items().empty() ? std::string() : answered.data->root()["log"].items().front()["id"].text().value_or("");
            if (shown == agreed && shown_head != head) shown_head = head, ++agreement;
        });
    }
    void arrived() {
        // From now on what the others change is told with the texts it left.
        ask(std::format(R"({{"op":"subscribe","sources":"project","ahead":4,"known":{}}})", known()), [](const Gathered&) {});
        const bool back = state == State::away;
        state = State::here;
        met = true;
        why.clear();
        wait = least_wait;
        look = {};
        say(back ? std::string("back with the project's authority") : std::format("joined as {}", as));
        studio.refresh();
    }
    // The authority's texts now, and those here: what was made here while away merged with what changed there, as each
    // domain knows its structure, and put in as one edit that expects what it was merged with. Both changed one place:
    // what was made here is offered as a branch, for a person to merge.
    void come_back(Texts now) {
        const Texts mine = here();
        facts = rule().facts ? rule().facts->last() : 0;  // what was asked until now is in `mine`
        // Texts of a project of its own here, in no way this one's copy: putting the authority's in their place would lose
        // them, so nothing is.
        if (!met && !mine.empty() && mine != now)
            return refused(std::format("{} holds a project of its own: join in an empty directory (or none: one is made for it)", mcpplibs::os::fs::utf8(project.directory())));
        if (!met || mine == shown || mine == now) {
            agree(std::move(now));
            if (here() != agreed) show();
            else shown = agreed, shown_head = head, ++agreement;
            return arrived();
        }
        auto merged = agent::merged(*project.sources(), shown, now, mine);
        if (!merged || !merged->conflicts.empty()) {
            std::string places;
            if (merged)
                for (const agent::MergeConflict& conflict : merged->conflicts) places += std::format("{}{}{}", places.empty() ? "" : ", ", conflict.address, conflict.property.empty() ? "" : " " + conflict.property);
            return offer(mine, std::move(now), merged ? std::format("both changed {}", places) : merged.error());
        }
        const agent::SourceChanges changes = agent::changes_between(now, merged->texts);
        if (changes.empty()) {
            agree(std::move(now));
            show();
            return arrived();
        }
        ask(std::format(R"({{"op":"project.edit","texts":{},"expects":{}}})", agent::json_of(changes), agent::expectation(changes, now)),
            [this, mine, now, texts = std::move(merged->texts), count = changes.size()](const Gathered& answered) mutable {
                if (answered.done) {
                    // What was asked here since the texts were read is still to be told: over the merged ones.
                    std::vector<std::string> since = writes();
                    agree(std::move(texts));
                    for (std::string& each : since) under_way.push_back({++number, std::move(each)});
                    show();
                    arrived();
                    for (const Asked& each : std::exchange(under_way, {})) tell(each.line);
                    return say(std::format("what was made here while away is in the project: {} source(s) merged", count));
                }
                if (answered.code == "conflict") return meet();  // changed again meanwhile: merged with what is there now
                offer(mine, std::move(now), answered.text);
            });
    }
    void offer(const Texts& mine, Texts now, std::string reason) {
        agent::SourceChanges whole;
        for (const auto& [path, text] : mine) whole.emplace(path, text);
        const std::string name = std::format("{:%Y%m%d-%H%M%S}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
        ask(std::format(R"({{"op":"project.history.offer","base":{},"texts":{},"name":{},"message":"edits made while away"}})", json_text(shown_head.empty() ? "HEAD" : shown_head), agent::json_of(whole),
                        json_text(name)),
            [this, now = std::move(now), reason = std::move(reason)](const Gathered& answered) mutable {
                if (answered.done && answered.data) {
                    offered = answered.data->root()["branch"].text().value_or("");
                    say(std::format("what was made here while away is offered as {}, to be merged: {}", offered, reason));
                } else {
                    // Not taken there: kept here, a commit of this copy's own history.
                    agent::SubjectSession own({&project}, {.actor = openas::parse(as).value_or(openas::Actor{openas::Kind::person, "you", {}})});
                    own.request(R"({"op":"project.history.commit","message":"edits made while away"})", [](std::string_view) {});
                    say(std::format("what was made here while away is not taken by the authority ({}): it is kept in {}, its last commit", answered.text,
                                    mcpplibs::os::fs::utf8(project.directory())));
                }
                facts = rule().facts ? rule().facts->last() : 0;
                agree(std::move(now));
                show();
                arrived();
            });
    }

    // --- what is asked here, there ---

    // This window's writes since they were last read, whoever here asked them: the person, an agent, a plugin.
    [[nodiscard]] std::vector<std::string> writes() {
        std::vector<std::string> out;
        if (!rule().facts || rule().facts->last() == facts) return out;
        for (const agent::Fact& fact : rule().facts->read({.since = facts, .limit = 1024})) {
            facts = std::max(facts, fact.id);
            if (fact.outcome == "done" && fact.effect != openas::Effect::read && theirs.contains(fact.subject) && !fact.request.empty()) out.push_back(fact.request);
        }
        return out;
    }
    void tell(std::string request) {
        const std::uint64_t mine = ++number;
        under_way.push_back({mine, request});
        ask(std::move(request), [this, mine](const Gathered& answered) {
            std::erase_if(under_way, [&](const Asked& one) { return one.number == mine; });
            if (answered.done) return void(check = Clock::now() + settled);
            // Not taken: what is here is made what is there again.
            say(std::format("not taken by the project's authority ({}): {}", answered.code, answered.text));
            why = answered.text;
            take();
        });
    }

    // --- what the others do ---

    void pushed(const remote::Pushed& news) {
        const std::string me = short_of(as);
        std::vector<agent::Delta> changes;
        bool texts = news.lost, own = false;
        for (const std::string& each : news.changes) {
            const auto read = mlibs::json::Document::parse(each, "change");
            if (!read) continue;
            const auto change = read->root();
            const std::string subject = change["subject"].text().value_or(""), by = change["by"].text().value_or("");
            if (subject == "project") stand();
            if (subject != "project" && !theirs.contains(subject)) {
                look = {};  // the workbench there: who is where
                continue;
            }
            if (by == me) {
                own = true;  // this window's own coming back, or another of the same participant's
                continue;
            }
            texts = true;
            changes.push_back({.subject = subject, .address = change["address"].text().value_or(""), .property = change["property"].text().value_or(""),
                               .kind = change["kind"].text().value_or("set"), .value = change["value"] ? change["value"].dump() : std::string(), .undo = {},
                               .actor = openas::parse(by).value_or(openas::Actor{openas::Kind::agent, by, {}})});
        }
        // In this window's book too: who changed what, and that an `undo` here is never put over it.
        if (rule().changes && !changes.empty()) (void)rule().changes->publish(std::move(changes));
        // The texts they left, with every request answered before this in them; asked for where they did not come.
        if (!news.sources.empty()) {
            const auto read = mlibs::json::Document::parse(news.sources, "sources");
            auto now = read ? taken(read->root()) : std::expected<Texts, std::string>(std::unexpected(std::string("they do not read")));
            if (now) {
                agree(std::move(*now));
                if (!under_way.empty() || here() != agreed) show();
                texts = false;
            }
        }
        if (texts) take();
        else if (own && !check) check = Clock::now() + settled;
    }
    // This window's person's place and holds told; the others' looked at.
    void places(Clock::time_point now) {
        if (const auto chosen = studio.workbench().selection(openas::format(openas::parse(as).value_or(openas::Actor{openas::Kind::person, "you", {}}))); chosen != selection) {
            selection = chosen;
            std::string addresses;
            for (const std::string& address : chosen) addresses += std::format("{}{}", addresses.empty() ? "" : ",", json_text(address));
            const std::string in = studio.workbench().selected_in(as);
            ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json_text(in.empty() ? studio.domain() : in), addresses), [](const Gathered&) {});
        }
        if (rule().claims && rule().clock) {
            const double at = rule().clock();
            std::map<std::string, double, std::less<>> held;
            for (const agent::Claim& claim : rule().claims->held(at)) {
                if (others.contains(short_of(claim.actor)) || claim.kind != agent::ClaimKind::edit || !theirs.contains(domain_of(claim.part))) continue;
                const std::string key = std::format("{}\n{}", claim.part, claim.property);
                held[key] = claim.until;
                if (const auto told = claims.find(key); told != claims.end() && told->second == claim.until) continue;
                ask(std::format(R"({{"op":"claim","at":{},"property":{},"subtree":{},"intent":{},"seconds":{:.3f}{}}})", json_text(claim.part), json_text(claim.property), claim.subtree,
                                json_text(claim.intent), std::max(1.0, claim.until - at), agent::reach_members(claim.reach)),
                    [](const Gathered&) {});
            }
            for (const auto& [key, until] : claims)
                if (!held.contains(key) && until > at) {  // let go before its end
                    const auto split = key.find('\n');
                    ask(std::format(R"({{"op":"release","at":{},"property":{}}})", json_text(key.substr(0, split)), json_text(key.substr(split + 1))), [](const Gathered&) {});
                }
            claims = std::move(held);
        }
        if (looking || now < look) return;
        looking = true;
        look = now + looked;
        ask(R"({"op":"workbench.participants"})", [this](const Gathered& answered) {
            looking = false;
            if (!answered.data) return;
            const std::string me = short_of(as);
            for (const auto& each : answered.data->root()["participants"].items()) {
                const std::string who = each["actor"].text().value_or("");
                const auto actor = openas::parse(who);
                if (!actor || who == me) continue;
                others.insert(who);
                // Their selection as the authority has it, into the book here.
                std::vector<agent::Target> chosen;
                for (const auto& address : each["selection"].items()) chosen.push_back({each["selected_in"].text().value_or(studio.domain()), address.text().value_or("")});
                rule().presence->select(who, std::move(chosen), rule().clock ? rule().clock() : 0);
                if (!rule().claims || !rule().clock) continue;
                for (const auto& claim : each["claims"].items())
                    (void)rule().claims->claim({.part = claim["part"].text().value_or(""), .property = claim["property"].text().value_or(""), .subtree = claim["subtree"].boolean().value_or(false),
                                                .intent = claim["intent"].text().value_or(""), .seconds = held_for, .reach = {}},
                                               who, rule().clock());
            }
        });
    }

    // --- kept for the next time ---

    // What was last agreed, so that a window opened again merges what was made in it while away, whatever it was away for.
    void keep() {
        if (options.kept.empty() || !met || kept == agreement) return;
        agent::SourceChanges whole;
        for (const auto& [path, text] : shown) whole.emplace(path, text);
        std::error_code error;
        std::filesystem::create_directories(options.kept.parent_path(), error);
        if (mcpplibs::os::fs::write_atomic(options.kept, std::format("{{\"$format\":\"following@1\",\"authority\":{},\"workspace\":{},\"head\":{},\"texts\":{}}}\n", json_text(options.invitation.authority.hex()), json_text(options.invitation.workspace),
                                                                     json_text(shown_head), agent::json_of(whole))))
            kept = agreement;
    }
    void remember() {
        if (options.kept.empty()) return;
        const auto text = mcpplibs::os::fs::read(options.kept);
        const auto read = text ? mlibs::json::Document::parse(*text, "following.json") : std::expected<mlibs::json::Document, mlibs::json::Problem>(std::unexpect);
        if (!read || read->root()["$format"].text() != "following@1" || read->root()["authority"].text() != options.invitation.authority.hex() ||
            read->root()["workspace"].text() != options.invitation.workspace)
            return;
        const auto texts = agent::read_source_changes(read->root()["texts"]);
        if (!texts) return;
        shown = agreed = agent::with_changes({}, *texts);
        shown_head = head = read->root()["head"].text().value_or("");
        for (const auto& [path, text_there] : shown) theirs.emplace(domain_of(path));
        met = true;
        state = State::away;
    }

    void step() {
        const auto now = Clock::now();
        given_up.reset();
        if (state == State::refused) return;
        // What was asked here, before anything that comes is put over it.
        if (state == State::here)
            for (std::string& each : writes()) tell(std::move(each));
        if (!line.session) {
            if (!joining) {
                if (now < retry) return;
                begin();
                if (!joining) return;
            }
            auto made = joining->poll();
            if (!made) {
                // Refused by the authority itself, or never reached: the first is for good, the other is tried again.
                if (made.error().contains("refused this identity") || made.error().contains("not the authority's expected")) return refused(made.error());
                return away(made.error());
            }
            if (!*made) return;
            joining.reset();
            line.session = std::move(*made);
            line.session->live();
            return meet();
        }
        (void)line.session->poll([this](const remote::Pushed& news) { pushed(news); });
        if (state == State::refused) return;  // an answer refused this copy: the session is given up
        line.session->poll();
        for (agent::ProxySubject* each : {history.get(), authority.get()}) each->poll();
        if (state == State::refused) return;
        if (!line.session->lost().empty()) return away(std::string(line.session->lost()));
        if (state != State::here) return;
        if (check && now >= *check && under_way.empty()) take();
        places(now);
        if (now >= keeping) {
            keep();
            keeping = now + 1s;
        }
    }
};

std::string_view name_of(Following::State state) noexcept {
    switch (state) {
        case Following::State::joining: return "joining";
        case Following::State::here: return "here";
        case Following::State::away: return "away";
        case Following::State::refused: return "refused";
    }
    return "?";
}

Following::Following(Studio& studio, ProjectHistory& project, Options options) : impl_(std::make_unique<Impl>(studio, project, std::move(options))) {
    impl_->as = openas::format(impl_->options.invitation.grant.actor);
    impl_->remember();
}
Following::~Following() {
    impl_->keep();
    for (agent::ProxySubject* each : {impl_->history.get(), impl_->authority.get()})
        if (each) impl_->studio.remove_subject(each);
    impl_->alive.reset();
}

void Following::poll() { impl_->step(); }

Following::Link Following::link() const {
    const Impl& impl = *impl_;
    Link out{.state = impl.state, .as = impl.as, .why = impl.why, .offered = impl.offered, .waiting = impl.under_way.size(), .round_trip = {}};
    if (impl.line.session) out.round_trip = impl.line.session->round_trip();
    return out;
}

}  // namespace mstudio::editors
