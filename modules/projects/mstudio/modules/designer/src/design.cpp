// Live Design's designer (D-149, D-151): what a player in development mode
// is designed with — the design.* verbs (Live Design's catalog,
// design.ops.xdef.ts), the history, previews and variants in stand-ins, the
// timeline. It works with the player's sources through the player's API, and
// says it is there as the program starts (provide_designer): a program that
// links mstudio.designer has it, a release (which does not) has none.
module mstudio.designer;

import std;
import mcpplibs.os;
import omui.core;
import omui.view;
import omui.abi;
import omui.semantic;
import omui.agent;
import omui.player;
import omui.ui.base;
import omui.film;
import omui.lang.ts;
import mlibs.error;
import mlibs.image;
import meng.agent;
import mrender.raster;
import hanim.core;
import hanim.timeline;
import :checks;
import :texts;
import :views;

namespace mstudio::designer {

using namespace omui;  // the framework it designs with, by its names
using mlibs::log::Log;

namespace {

constexpr Log log{"designer"};

using player::Language, player::Player, player::Twin;
using player::collect, player::read_file;

// A picture written as a PNG file.
std::expected<void, std::string> write_picture(const std::filesystem::path& file, const mrender::raster::Surface& picture) {
    return mlibs::image::save_png(file, {reinterpret_cast<const std::uint8_t*>(picture.row(0)), picture.width(), picture.height(), picture.width() * 4,
                                         mlibs::image::Alpha::premultiplied});
}

// Where a film's camera looks: the window's point at the picture's centre, and how near (1: the whole window).
struct Look {
    double x = 0, y = 0, zoom = 1;
};

// The look that shows the whole of `region`: as near as it fits, kept inside the window (hanim.timeline's framed).
Look look_at(const Rect& region, Size window) {
    const double zoom = std::max(1.0f, std::min(window.width / std::max(1.0f, region.width), window.height / std::max(1.0f, region.height)));
    const auto shown = hanim::timeline::framed({.x = region.x + region.width / 2.0, .y = region.y + region.height / 2.0, .zoom = zoom}, window.width, window.height);
    return {shown.x + shown.width / 2, shown.y + shown.height / 2, zoom};
}

// A shot of the design's film as a cut of `frames` frames: its step shown (`state`), the camera moving from where the
// last shot left it to where this one looks over its first 0.6 s, its words coming and going as a show's captions do.
hanim::timeline::Timeline shot_cut(Size window, int fps, std::int64_t frames, const Look& from, const Look& to, const std::string& state, const std::string& words) {
    namespace timeline = hanim::timeline;
    timeline::Timeline cut;
    cut.name = "shot";
    cut.rate = {fps, 1};
    cut.width = static_cast<std::int32_t>(std::lround(window.width));
    cut.height = static_cast<std::int32_t>(std::lround(window.height));
    const mlibs::time::Flicks length = cut.rate.frame_time(frames);
    const hanim::seconds arrive = cut.rate.time_of(std::clamp<std::int64_t>(std::llround(0.6 * fps), 1, std::max<std::int64_t>(1, frames)));
    const auto moving = [&](std::string name, double first, double last) {
        timeline::Property property{.name = std::move(name)};
        property.keys.key(hanim::seconds{0}, first, hanim::ease::standard).key(arrive, last);
        return property;
    };
    const mlibs::time::Flicks fade = std::min(cut.rate.frame_time(std::llround(timeline::Direction{}.fade * fps)), length / 2);
    cut.tracks.push_back({.name = "states", .kind = timeline::Kind::video, .clips = {{.name = state, .source = state, .length = length}}});
    cut.tracks.push_back({.name = "camera",
                          .kind = timeline::Kind::animation,
                          .clips = {{.name = "camera", .source = "camera", .length = length,
                                     .properties = {moving("x", from.x, to.x), moving("y", from.y, to.y), moving("zoom", from.zoom, to.zoom)}}}});
    cut.tracks.push_back({.name = "captions",
                          .kind = timeline::Kind::events,
                          .clips = {{.name = words, .source = "caption", .length = length, .fade = {.in = fade, .out = fade}}}});
    return cut;
}

class Design final : public player::Designer, private DesignSources {
public:
    explicit Design(Player& designed) : player(designed), rt(designed.runtime()), history(designed.manifest().base / ".omui" / "design") { verbs(); }
    // A source read again from its file (the player's): a change no participant made here.
    void reloaded(std::string_view path) override {
        known.saved(path);
        checks.moved(design_texts());
        steps.drop(path);  // its file was written: nothing of it differs from what is on disk
        publish();
    }
    ~Design() override {
        // Its verbs and its overlays go with it.
        for (const auto& name : added) (void)rt.verbs().remove(name);
        for (const std::string_view slot : {"design-preview", "design-variants", "design-timeline"}) rt.unmount(slot);
        if (pointing) rt.cancel(pointing), rt.point_out(NodeId{}, "");
    }

private:
    Player&                  player;
    Runtime&                 rt;
    std::vector<std::string> added;  // the verbs it added
    // Live Design's history (D-151): states of the design on branches, beside the application.
    meng::agent::History history;
    HistoryVerbs  held{rt, history, *this};  // the history's verbs, over the player's sources (DesignSources below)
    std::string   intent;  // what the design session is doing (design.begin): each step's commit says it
    // Where each participant worked in the last half minute: what tells it a definition used there changed (D-488).
    struct Working {
        std::string who, path, key, said;
        double      at = 0;
    };
    std::vector<Working> working;
    bool writing_whole = false;  // the edit under way is a whole text its writer then has
    static constexpr double working_for = 30;
    // What a participant is told with its next answer: a place another put in over its own, a definition changed.
    std::map<std::string, Value::List> told;
    Texts         known;   // the texts each participant had, and who changed each source since
    DesignSteps   steps;   // each step since the files were last written
    // What an agent's change brought wrong, looked for while it thinks (D-486).
    Checks        checks{rt, [this]() -> std::expected<std::unique_ptr<Twin>, std::string> {
                             auto made = twin(false);
                             if (!made) return std::unexpected(made.error().text());
                             return std::move(*made);
                         }};
    Signal<DesignChanges> changes;  // what the mark, the card and the window show: the steps, and the net lines

    // The window of changes (LD4): beside the application's on a host with more windows than one. Its buttons act as
    // the person, on the application's runtime, and on nothing once this designer is gone.
    Signal<ChangesShown>  chosen;
    std::shared_ptr<int>  there = std::make_shared<int>(0);
    std::uint64_t         pointing = 0;  // what "show where" points out is let go after a moment

    void as_person(std::string_view verb, Value args) {
        Invocation call;
        call.args = std::move(args);
        call.actor = {"person", "developer", {}};
        (void)rt.verbs().invoke(verb, call);
    }
    void show_where(std::uint64_t id) {
        const DesignStep* step = steps.find(id);
        if (!step || step->node.empty()) return;
        (void)rt.reveal(step->node);
        rt.point_out(NodeId{}, step->node);
        if (pointing) rt.cancel(pointing);
        pointing = rt.after(seconds(2.0), [this] {
            pointing = 0;
            rt.point_out(NodeId{}, "");
        });
    }
    // At the end of the window's bar: the mark while something changed; pointing at it shows the card, pressing it
    // opens the window. Nothing once this designer is gone.
    std::function<View()> tools() override {
        return [this, held = std::weak_ptr<int>(there)]() -> View {
            return dynamic([this, held] {
                std::vector<Element> out;
                if (held.expired()) return out;
                const DesignChanges& model = changes.get();
                if (model.added == 0 && model.removed == 0) return out;
                out.push_back(row({.id = "design", .align = "center"},
                                  {changes_mark({.model = changes,
                                                 .on_press =
                                                     [this, held] {
                                                         if (!held.expired()) as_person("design.changes.window", Value{}.set("open", true));
                                                     }}),
                                   hover_card({.id = "about", .label = changes_window_title(player.manifest().title)}, {changes_card({.model = changes})})}));
                return out;
            });
        };
    }
    Element changes_window() {
        const std::weak_ptr<int> held = there;
        return changes_view({.model = changes,
                             .shown = chosen,
                             .take_back =
                                 [this, held](std::uint64_t step) {
                                     if (!held.expired()) as_person("design.changes.revert", Value{}.set("step", static_cast<std::int64_t>(step)));
                                 },
                             .show_where =
                                 [this, held](std::uint64_t step) {
                                     if (!held.expired()) show_where(step);
                                 }});
    }

    // Showing (LD3, D-480, D-485): a design change is followed by the person where a window is shown, or where
    // design.pace says so — the application at the newest at once, the picture place by place (omui.view:unshown).
    std::string                  seeing;            // "steps", "faster" or "result"; empty: steps where a window is shown
    std::uint64_t                changes_made = 0;  // the participants' changes numbered
    std::optional<std::uint32_t> step_of;           // a batch's step being made
    std::optional<Value>         saying;            // … and its words
    [[nodiscard]] bool followed() const {
        return seeing != "result" && (!seeing.empty() || (window().host() && window().shown()));
    }

    // Each source's net lines in and out against its file: what a person sees in a diff of the files.
    struct Net {
        std::string             path;
        meng::agent::LineCounts counts;
    };
    std::vector<Net> net_lines() const {
        std::vector<Net> out;
        for (const Player::Source& source : player.sources()) {
            if (!source.edited) continue;
            const auto running = player.text(source.path);
            const auto disk = read_file(player.source_file(source.path));
            if (!running || !disk) continue;
            const auto counts = meng::agent::line_counts(meng::agent::text_hunks(*disk, *running));
            if (counts.added != 0 || counts.removed != 0) out.push_back({source.path, counts});
        }
        return out;
    }
    void publish() {
        DesignChanges now{.steps = steps.all()};
        for (const Net& net : net_lines()) now.added += net.counts.added, now.removed += net.counts.removed;
        changes.set(std::move(now));
    }
    // The steps made since the last call are kept with their commit ("" where none) and in `words` (empty: their own).
    void stepped(const std::string& commit, const std::string& words = {}) {
        steps.named(commit, words);
        publish();
    }
    // Who asks, whatever they came through (meng.agent's participant).
    std::string participant() const {
        const auto by = rt.current_invocation();
        return by ? meng::agent::participant_of(by->actor.text()) : std::string("person");
    }
    // A source's text run as the player runs an edit, and known as the asker's change, said as its maker does (`say`), else
    // as `words` say.
    std::expected<Value, Failure> edit_source(const std::string& path, std::string_view text, std::string_view words) {
        const std::string before = player.text(path).value_or(std::string());
        // Followed (LD3): what it changes is held as it is on screen and shown place by place.
        const bool follow = followed();
        const Runtime::DesignPresentation presentation = rt.design_presentation();
        if (follow) {
            if (!step_of) ++changes_made;  // a batch is one change
            rt.follow_design(Runtime::Followed{participant(), changes_made});
            rt.set_design_presentation({presentation.kind, presentation.pace * (seeing == "faster" ? 2 : 1), true});
        }
        auto done = player.edit(path, text);
        if (follow) rt.set_design_presentation(presentation), rt.follow_design(std::nullopt);
        if (!done) return done;
        const auto by = rt.current_invocation();
        const Value* say = saying ? &*saying : by ? by->args.get("say") : nullptr;
        const std::string said(say && say->type() == Value::Type::text && !say->as_string().empty() ? say->as_string() : words);
        if (follow) {
            std::vector<std::string> places;
            if (const Value* changes = done->get("changes"))
                for (const std::string_view kind : {"changed", "added", "removed"})
                    if (const Value* list = changes->get(kind); list && list->list())
                        for (const Value& node : *list->list())
                            if (const Value* id = node.get("id")) places.emplace_back(id->as_string());
            rt.name_unshown(places, said, step_of.value_or(0));
        }
        const std::string after = player.text(path).value_or(std::string()), who = participant();
        rt.changed_one(step_of ? std::nullopt : one_place(path, before, after, said));
        known.changed(who, path, before, after, places_between(before, after), said, rt.now().count(), writing_whole);
        const Value* node = done->get("node");
        steps.record(who, said, path, before, after, node ? std::string(node->as_string()) : std::string(), rt.now().count());
        wrote(path, before, after, said);
        if (player.options().twin) {
            if (by && !by_person(who)) {
                auto from = design_texts();
                from[path] = before;
                checks.changed(who, std::move(from), design_texts());
            } else {
                checks.moved(design_texts());
            }
        }
        return done;
    }

    // ── several at once (D-488): a place is a definition, an item of a list, a property of a component ──

    // What `after` differs from `before` in, by places (none where one does not read): compared once a write.
    std::span<const omui::lang::ts::PlaceChange> places_between(std::string_view before, std::string_view after) {
        if (compared_before != before || compared_after != after) {
            compared_before = std::string(before);
            compared_after = std::string(after);
            auto made = omui::lang::ts::place_changes(before, after);
            compared_places = made ? std::move(*made) : std::vector<omui::lang::ts::PlaceChange>();
        }
        return compared_places;
    }
    std::string                                compared_before, compared_after;
    std::vector<omui::lang::ts::PlaceChange> compared_places;

    // A change of one property of one component: where it is drawn, and its values where both are plain; what a press does
    // is told in its maker's words (D-481).
    std::optional<Runtime::OnePlace> one_place(const std::string& path, std::string_view before, std::string_view after, std::string_view words) {
        const auto changes = places_between(before, after);
        if (changes.size() != 1 || changes.front().edit == omui::lang::ts::PlaceEdit::moved || changes.front().place.property.empty()) return std::nullopt;
        const omui::lang::ts::PlaceChange& change = changes.front();
        const bool gone = change.edit == omui::lang::ts::PlaceEdit::removed;
        const auto node = node_of(path, after, change.place.component, gone ? change.was.begin : change.is.begin);
        if (!node) return std::nullopt;
        // (What is inside a property's value — the code a press runs, one item of a list — has the property's name, not its value.)
        const std::string& named = change.place.property;
        const bool whole = change.place.key.ends_with(std::format("/{}", named.substr(named.rfind('.') + 1)));
        const auto was = plain_value(change.before), is = plain_value(change.after);
        if (!whole || !was || !is) return Runtime::OnePlace{rt.path(*node), std::string(words), {}, {}};
        return Runtime::OnePlace{rt.path(*node), named, *was, *is};
    }
    // The value a property's text gives (`width: 280`), as JSON: a number, a word or a text; "null" where there is none.
    // None: it is worked out by code.
    static std::optional<std::string> plain_value(std::string_view text) {
        if (text.empty()) return "null";
        const auto trimmed = [](std::string_view part) {
            const auto first = part.find_first_not_of(" \t\n,"), last = part.find_last_not_of(" \t\n,");
            return first == std::string_view::npos ? std::string_view() : part.substr(first, last - first + 1);
        };
        std::string_view value = trimmed(text);
        const auto colon = value.find(':');
        if (colon != std::string_view::npos && value.substr(0, colon).find_first_of("\"'`({[") == std::string_view::npos) value = trimmed(value.substr(colon + 1));
        if (value.size() >= 2 && (value.front() == '\'' || value.front() == '`') && value.back() == value.front() && !value.contains("${") && !value.contains('\\'))
            return Value(std::string(value.substr(1, value.size() - 2))).json();
        const auto read = parse_json(value);
        return read && !read->map() && !read->list() ? std::optional(read->json()) : std::nullopt;
    }

    static bool by_person(std::string_view who) { return who.starts_with("person"); }
    static bool truthy(const Value* given) { return given && given->type() == Value::Type::boolean && given->as_bool(); }
    static Failure stale(const Texts::Refusal& refusal) { return Failure{mlibs::error::Kind::stale, refusal.why, refusal.way}; }

    // The node that draws the component `id` written around byte `offset` of `text`, as the source `path` runs now.
    std::optional<NodeId> node_of(std::string_view path, std::string_view text, std::string_view id, std::size_t offset) const {
        if (id.empty()) return std::nullopt;
        const std::string file = generic_utf8(player.source_file(path)), tail = std::format("/{}", id);
        auto line = 1 + static_cast<std::uint32_t>(std::ranges::count(text.substr(0, std::min(offset, text.size())), '\n'));
        for (; line >= 1; --line)
            for (const NodeId node : rt.built_on(file, line))
                if (const std::string at = rt.path(node); at == id || at.ends_with(tail)) return node;
        return std::nullopt;
    }

    // What a change made: each place it changed is its maker's to see for half a minute (ui.claims lists it, refusing
    // no one), and those who work at a place that uses a definition it changed are told.
    void wrote(std::string_view path, std::string_view before, std::string_view after, std::string_view say) {
        const auto by = rt.current_invocation();
        const std::string who = participant();
        const double now = rt.now().count();
        std::erase_if(working, [&](const Working& at) { return now - at.at > working_for; });
        for (const omui::lang::ts::PlaceChange& change : places_between(before, after)) {
            if (change.edit == omui::lang::ts::PlaceEdit::removed) continue;
            if (change.place.component.empty() && !change.place.definition.empty())
                tell_users(who, path, after, change);
            if (by_person(who) || !by) continue;
            std::erase_if(working, [&](const Working& at) { return at.who == who && at.path == path && at.key == change.place.key; });
            working.push_back({who, std::string(path), change.place.key, change.place.said(), now});
            std::string part;
            if (const auto node = node_of(path, after, change.place.component, change.is.begin))
                part = rt.path(*node);
            else if (!change.place.definition.empty())
                part = std::format("{}#{}", path, change.place.definition);
            if (!part.empty())
                (void)rt.claim({.part = std::move(part), .property = change.place.property, .intent = std::string(say),
                                .seconds = working_for, .kind = meng::agent::ClaimKind::work},
                               by->actor);
        }
    }

    // Whether `text` names `name`: the word, not a part of one.
    static bool names(std::string_view text, std::string_view name) {
        const auto letter = [](char at) {
            return std::isalnum(static_cast<unsigned char>(at)) || at == '_' || at == '$' || (static_cast<unsigned char>(at) & 0x80);
        };
        for (std::size_t at = text.find(name); at != std::string_view::npos; at = text.find(name, at + 1))
            if ((at == 0 || !letter(text[at - 1])) && (at + name.size() >= text.size() || !letter(text[at + name.size()])))
                return true;
        return false;
    }

    void tell_users(const std::string& who, std::string_view path, std::string_view after,
                    const omui::lang::ts::PlaceChange& change) {
        std::map<std::string, Value::List> users;  // who → the places it works at that use it
        for (const Working& at : working) {
            if (at.who == who || at.path != path) continue;
            // The whole component it works at uses what its text names, not only the property it set.
            std::string_view key = at.key;
            if (const auto id = key.rfind("/#"); id != std::string_view::npos)
                key = key.substr(0, key.find('/', id + 1));
            const auto text = omui::lang::ts::place_text(after, key);
            if (text && key != change.place.key && names(*text, change.place.definition))
                users[at.who].push_back(Value(at.said));
        }
        for (auto& [user, places] : users)
            told[user].push_back(Value{}
                                     .set("definition", change.place.definition)
                                     .set("path", std::string(path))
                                     .set("by", who)
                                     .set("was", change.before)
                                     .set("now", change.after)
                                     .set("used_at", Value(std::move(places))));
    }

    // Places another had changed and this one put in over: the other is told, the writer too.
    void insisted(Value& answer, std::string_view path, std::string_view after, std::span<const Texts::Clash> clashes) {
        if (clashes.empty()) return;
        Value::List over;
        for (const Texts::Clash& clash : clashes) {
            over.push_back(Value(clash.said));
            const auto now = omui::lang::ts::place_text(after, clash.key);
            told[clash.who].push_back(Value{}
                                          .set("place", clash.said)
                                          .set("path", std::string(path))
                                          .set("by", participant())
                                          .set("yours", clash.to)
                                          .set("now", now ? *now : std::string()));
        }
        answer.set("over", Value(std::move(over)));
    }

    // An agent's change waits for a claim another holds on what it changes (ui.claim; a review's mark): the text is
    // held as the node is. A person is never held.
    std::optional<Failure> claimed(std::string_view path, std::string_view running,
                                   std::span<const omui::lang::ts::PlaceChange> changes) {
        std::vector<meng::agent::Claim> holds = rt.claims();
        if (const auto& book = rt.kernel_books().claims)
            for (meng::agent::Claim& held : book->held(rt.now().count()))
                if (held.kind == meng::agent::ClaimKind::review) holds.push_back(std::move(held));
        const std::string who = participant();
        for (const meng::agent::Claim& held : holds) {
            if (held.kind != meng::agent::ClaimKind::edit && held.kind != meng::agent::ClaimKind::review) continue;
            if (meng::agent::participant_of(held.actor) == who) continue;
            std::string_view part = held.part;
            if (part.starts_with("ui/")) part.remove_prefix(3);
            const auto place = place_of(part);
            if (!place || place->path != path) continue;
            const auto call = omui::lang::ts::builder_call_at(running, place->line, place->column);
            if (!call) continue;
            for (const omui::lang::ts::PlaceChange& change : changes) {
                if (change.was.begin >= call->end || change.was.end <= call->start) continue;
                const bool inside = change.edit == omui::lang::ts::PlaceEdit::changed;
                if (inside && !held.subtree && call->children && change.was.begin >= call->children->first &&
                    change.was.begin < call->children->second)
                    continue;
                if (inside && !held.property.empty() && change.place.property != held.property &&
                    !change.place.property.starts_with(held.property + "."))
                    continue;
                const double left = std::max(0.0, held.until - rt.now().count());
                return Failure{mlibs::error::Kind::refused,
                               std::format("{} holds `{}`{}: {} waits (it said: {}){}; nothing is changed", held.actor, part,
                                           held.property.empty() ? "" : std::format(" ({})", held.property), change.place.said(),
                                           held.intent.empty() ? "nothing" : held.intent,
                                           held.kind == meng::agent::ClaimKind::review ? std::string() : std::format(", {:.0f} s more", left)),
                               "work at another place, or make this change after the claim ends"};
            }
        }
        return std::nullopt;
    }

    // Whether this change may be made: nothing it changes is claimed by another, and no place of it has gone back and
    // forth so often that it is the person's to say (the question is put to them, on the node).
    std::expected<void, Failure> may_write(const std::string& path, std::string_view running, std::string_view after) {
        const std::string who = participant();
        if (by_person(who)) return {};
        const auto changes = places_between(running, after);
        if (auto held = claimed(path, running, changes)) return std::unexpected(std::move(*held));
        const auto& annotations = rt.kernel_books().annotations;
        while (const auto turn = known.third_round(who, path, changes)) {
            std::uint64_t question = turn->asked;
            if (question != 0 && annotations)
                if (const auto asked = annotations->find(question); asked && asked->resolved) {
                    known.settled(path, turn->key);
                    continue;
                }
            if (question == 0 && annotations) {
                std::string address = path;
                for (const omui::lang::ts::PlaceChange& change : changes)
                    if (change.place.key == turn->key)
                        if (const auto node = node_of(path, running, change.place.component, change.was.begin)) address = rt.path(*node);
                question = annotations->add(
                    "ui", std::move(address), "",
                    meng::agent::Remark{.by = who,
                                        .text = std::format("{} and {} have put {} back and forth: which is it to be?", who, turn->other, turn->said),
                                        .at = rt.now().count()});
                known.asked(path, turn->key, question);
            }
            return std::unexpected(Failure{
                mlibs::error::Kind::refused,
                std::format("{}: {} and {} have put it back and forth, so it is the person's to say (annotation {}); nothing is changed",
                            turn->said, who, turn->other, question),
                "go on at another place: the person's answer, or their own change there, ends it"});
        }
        return {};
    }

    // What the person expects of the design, in their words and as a query
    // that holds or does not (design.expect); design.check reads them against
    // the tree as it is — facts, not an account of them.
    // A motion expected (§2.12.4: "it opens in 300–400 ms and springs at most
    // 10%"): after an action, how a node's drawn box moves — measured, not
    // read off the tree, whose bounds are the target's (S-6).
    struct Motion {
        std::string                              act_node, action;
        Value                                    args;
        std::string                              node, measure = "height";  // height, width, x or y
        std::optional<std::pair<double, double>> within_ms;
        std::optional<double>                    overshoot;  // at most, of the distance moved

        static std::expected<Motion, std::string> parse(const Value& value) {
            Motion motion;
            const Value* act = value.get("act");
            if (!act || !act->get("node") || !act->get("action"))
                return std::unexpected(std::string("a motion says what starts it: act {node, action, args?}"));
            motion.act_node = std::string(act->get("node")->as_string());
            motion.action = std::string(act->get("action")->as_string());
            if (const Value* given = act->get("args")) motion.args = *given;
            motion.node = std::string(value.get("node") ? value.get("node")->as_string() : act->get("node")->as_string());
            if (const Value* measure = value.get("measure")) motion.measure = std::string(measure->as_string());
            if (motion.measure != "height" && motion.measure != "width" && motion.measure != "x" && motion.measure != "y")
                return std::unexpected(std::format("a motion measures height, width, x or y — not `{}`", motion.measure));
            if (const Value* within = value.get("within_ms")) {
                if (!within->list() || within->list()->size() != 2) return std::unexpected(std::string("within_ms is [the least, the most]"));
                motion.within_ms = std::pair{(*within->list())[0].as_double(), (*within->list())[1].as_double()};
            }
            if (const Value* overshoot = value.get("overshoot"); overshoot && overshoot->is_number()) motion.overshoot = overshoot->as_double();
            return motion;
        }
        [[nodiscard]] Value to_value() const {
            Value value = Value{}
                              .set("act", Value{}.set("node", act_node).set("action", action).set("args", args))
                              .set("node", node)
                              .set("measure", measure);
            if (within_ms) value.set("within_ms", Value(Value::List{Value(within_ms->first), Value(within_ms->second)}));
            if (overshoot) value.set("overshoot", *overshoot);
            return value;
        }
    };
    struct Expectation {
        std::string           say;
        semantic::Query       query;
        bool                  absent = false;
        std::optional<Motion> motion;
        std::string           by;  // who expects it
    };
    static Value expectation_value(const Expectation& expected) {
        Value value = Value{}.set("say", expected.say);
        if (expected.motion) return value.set("motion", expected.motion->to_value());
        return value.set("query", expected.query.to_value()).set("absent", expected.absent);
    }
    static std::expected<Expectation, std::string> expectation_of(const Value& value) {
        Expectation expected{.say = std::string(value.get("say") ? value.get("say")->as_string() : "")};
        if (const Value* motion = value.get("motion")) {
            auto parsed = Motion::parse(*motion);
            if (!parsed) return std::unexpected(parsed.error());
            expected.motion = std::move(*parsed);
            if (expected.say.empty()) expected.say = motion->json();
            return expected;
        }
        const Value* query = value.get("query");
        if (!query) return std::unexpected(std::string("an expectation is a `query` (nodes there or absent) or a `motion`"));
        auto parsed = semantic::Query::parse(*query);
        if (!parsed) return std::unexpected(std::format("query: {}", parsed.error()));
        expected.query = std::move(*parsed);
        expected.absent = value.get("absent") && value.get("absent")->as_bool();
        if (expected.say.empty()) expected.say = query->json();
        return expected;
    }
    static bool expected_holds(const Expectation& expected, Runtime& on) {
        semantic::Tree tree(on);
        return expected.absent == tree.find(expected.query).empty();
    }

    // A text two made together is tried in a stand-in before it runs here, where something is expected of it
    // (design.expect; a motion is not measured here): that it runs, and that what either expects still holds. With
    // nothing expected no stand-in is made: the edit itself refuses a text that does not run.
    std::expected<void, Failure> merged_holds(const std::string& path, const std::string& sent, const std::string& merged) {
        const bool expected_here = std::ranges::any_of(expectations, [](const Expectation& expected) { return !expected.motion; });
        if (!player.options().twin || !expected_here) return {};
        const std::string who = participant();
        const auto other = known.another(who, path);
        const std::string with = other ? other->who : std::string("another");
        const auto refuse = [&](std::string why) {
            return std::unexpected(Failure{mlibs::error::Kind::stale,
                                           std::format("`{}`: merged with {}'s change {}; nothing is changed", path, with, why),
                                           "read design.sources and make your change on the text as it runs"});
        };
        const auto run = [&](const std::string& text) -> std::expected<std::unique_ptr<Twin>, std::string> {
            auto made = twin(false);
            if (!made) return std::unexpected(made.error().text());
            auto texts = design_texts();
            texts[path] = text;
            if (auto ran = (*made)->player().show(texts); !ran) return std::unexpected(std::format("{}", ran.error()));
            (*made)->settle();
            return std::move(*made);
        };
        auto together = run(merged);
        if (!together) return refuse(std::format("it does not run ({})", together.error()));
        std::unique_ptr<Twin> alone;  // the writer's change without the other's
        for (const Expectation& expected : expectations) {
            if (expected.motion || expected_holds(expected, (*together)->runtime())) continue;
            if (expected.by != who) {
                if (expected_holds(expected, rt))
                    return refuse(std::format("it no longer holds what {} expects of it (\"{}\")", expected.by, expected.say));
                continue;
            }
            if (!alone) {
                auto made = run(sent);
                if (!made) continue;
                alone = std::move(*made);
            }
            if (expected_holds(expected, alone->runtime()))
                return refuse(std::format("it no longer holds what you expect of it (\"{}\"), which your text alone does", expected.say));
        }
        return {};
    }

    std::vector<Expectation> expectations;
    // Where the person took the floor (design.handover): what they do after
    // it, done, is a scenario's steps (design.save_scenario).
    std::uint64_t handed_over_at = 0;

    // The expectations read against the tree as it is.
    Value check_expectations(std::span<const Expectation> list) {
        semantic::Tree tree(rt);
        Value::List results;
        std::size_t held = 0;
        for (const auto& x : list) {
            if (x.motion) {
                Value measured = motion_result(x);
                held += measured.get("holds")->as_bool();
                results.push_back(std::move(measured));
                continue;
            }
            const auto found = tree.find(x.query);
            const bool holds = x.absent ? found.empty() : !found.empty();
            held += holds;
            Value::List nodes;
            for (const auto& n : found) {
                const Value face = spec::to_value(n);
                nodes.push_back(Value{}.set("id", n.id).set("name", n.name).set("value", n.value).set("states", face.get("state") ? *face.get("state") : Value(Value::List{})));
            }
            Value one;
            one.set("say", x.say).set("holds", holds).set("found", Value(std::move(nodes)));
            // Not as expected: what the last press on the node came to (the recorder), or that it is not there.
            if (!holds && !x.query.id.empty()) {
                if (const NodeId node = rt.find(x.query.id); rt.valid(node)) {
                    if (const auto why = rt.explain(rt.screen_bounds(node).center())) one.set("last_press", why->summary);
                } else {
                    one.set("why", std::format("no node {}", x.query.id));
                }
            }
            results.push_back(std::move(one));
        }
        return Value{}.set("held", static_cast<double>(held)).set("of", static_cast<double>(list.size())).set("results", Value(std::move(results)));
    }
    // A design step that changed the design, kept as a commit (D-151: every
    // step is one): its intent, what it did, the semantic changes. Answered
    // with the commit's id; a step that changed nothing makes none.
    VerbResult step(VerbResult done, std::string what) {
        if (!done) return done;
        semantic::Tree tree(rt);
        const auto by = rt.current_invocation();
        const Value* changes = done->get("changes");
        // What the step does in its maker's words (`say`), else what it did, mechanically.
        if (const Value* say = saying ? &*saying : by ? by->args.get("say") : nullptr;
            say && say->type() == Value::Type::text && !say->as_string().empty())
            what = std::string(say->as_string());
        auto commit = history.commit(design_texts(), intent.empty() ? what : std::format("{} — {}", intent, what),
                                     by ? by->actor.text() : std::string("person"), agent::tree_hash(tree), std::nullopt,
                                     changes ? changes->json() : std::string());
        if (commit) done->set("commit", commit->id);
        stepped(commit ? commit->id : std::string(), what);
        held.see();  // the branch's last commit, the step's
        refresh_timeline();
        if (!followed()) mark(done->get("changes"), by ? by->actor.text() : std::string("person"), what);  // else as it is shown
        return done;
    }

    // The maker's note at the first node a committed step changed or added: an edit's own words put one there already
    // (the player's), a step that said nothing here. Where and what was done is the participants' layer's to show, from
    // the step's act (D-283, D-434).
    void mark(const Value* changes, const std::string& actor, std::string_view what) {
        if (!changes || !actor.starts_with("agent")) return;
        const double now = rt.now().count();
        if (std::ranges::any_of(rt.agent_notes(), [&](const AgentNote& note) { return note.actor == actor && note.at == now; })) return;
        for (const std::string_view kind : {"changed", "added"})
            if (const Value* list = changes->get(kind); list && list->list())
                for (const Value& node : *list->list())
                    if (const Value* id = node.get("id"); id && rt.valid(rt.find(id->as_string())))
                        return rt.note({.actor = actor, .text = std::string(what), .node = std::string(id->as_string())});
    }

    // One step taken back, what came after it kept; a step of its own.
    VerbResult take_back(std::uint64_t id) {
        const DesignStep* found = steps.find(id);
        if (!found) return std::unexpected(Failure{mlibs::error::Kind::not_found, std::format("no step {} is listed", id), "design.changes lists the steps"});
        const std::string path = found->path, words = found->say;
        const std::string before = player.text(path).value_or(std::string());
        auto without = steps.without(id, before);
        if (!without)
            return std::unexpected(Failure{mlibs::error::Kind::stale, without.error(), "take the later steps back first, or change the lines with design.edit"});
        // It writes as any edit does: not over what another holds, nor back and forth without a word.
        if (auto allowed = may_write(path, before, *without); !allowed) return std::unexpected(allowed.error());
        auto done = step(edit_source(path, *without, "took a step back"), std::format("took back: {}", words));
        if (done) done->set("source", changed_lines(before, *without));
        return done;
    }
    static Value step_value(const DesignStep& step) {
        Value::List hunks;
        for (const meng::agent::TextHunk& hunk : step.hunks) {
            Value::List gone, come;
            for (const std::string& line : hunk.removed) gone.push_back(Value(line));
            for (const std::string& line : hunk.added) come.push_back(Value(line));
            hunks.push_back(Value{}
                                .set("line", static_cast<std::int64_t>(hunk.line))
                                .set("before_line", static_cast<std::int64_t>(hunk.before_line))
                                .set("removed", Value(std::move(gone)))
                                .set("added", Value(std::move(come))));
        }
        return Value{}
            .set("id", static_cast<std::int64_t>(step.id))
            .set("who", step.who)
            .set("say", step.say)
            .set("path", step.path)
            .set("line", static_cast<std::int64_t>(step.line))
            .set("added", static_cast<std::int64_t>(step.added))
            .set("removed", static_cast<std::int64_t>(step.removed))
            .set("hunks", Value(std::move(hunks)))
            .set("node", step.node.empty() ? Value{} : Value(step.node))
            .set("at", step.at)
            .set("commit", step.commit.empty() ? Value{} : Value(step.commit));
    }

    // DesignSources: the player's sources, an edit run at once.
    std::map<std::string, std::string> texts() override { return design_texts(); }
    std::expected<Value, std::string> apply(const std::map<std::string, std::string>& texts, Runtime::DesignPresentation::Kind kind) override {
        return apply_texts(texts, kind);
    }
    std::string tree_hash() override {
        semantic::Tree tree(rt);
        return agent::tree_hash(tree);
    }

    // Every source's text as it runs now (edited, or its file's): a design's state.
    std::map<std::string, std::string> design_texts() {
        std::map<std::string, std::string> out;
        for (const Player::Source& source : player.sources())
            if (const auto text = player.text(source.path)) out.emplace(source.path, *text);
        return out;
    }

    // A state of the design put into the running application: each source
    // whose text differs edited as design.edit edits it, presented as `kind`
    // says (an edit grows in; an undo plays back; a switch carries what both
    // share), at the design's pace.
    std::expected<Value, std::string> apply_texts(const std::map<std::string, std::string>& texts,
                                                  Runtime::DesignPresentation::Kind kind = Runtime::DesignPresentation::Kind::edit) {
        rt.set_design_presentation({kind, pace});
        struct Back {
            Runtime& rt;
            double   pace;
            ~Back() { rt.set_design_presentation({Runtime::DesignPresentation::Kind::edit, pace}); }
        } back{rt, pace};
        Value::List changed;
        const std::string_view words = kind == Runtime::DesignPresentation::Kind::undo        ? "took steps back"
                                       : kind == Runtime::DesignPresentation::Kind::switch_to ? "showed another state of the design"
                                                                                               : "put texts in";
        for (const auto& [path, text] : texts) {
            const auto now = player.text(path);
            if (now && *now == text) continue;
            auto done = edit_source(path, text, words);
            if (!done) return std::unexpected(std::format("{}: {}", path, done.error()));
            changed.push_back(done->set("path", path));
        }
        return Value{}.set("edits", Value(std::move(changed)))
            .set("presented", kind == Runtime::DesignPresentation::Kind::undo        ? "undo"
                              : kind == Runtime::DesignPresentation::Kind::switch_to ? "switch"
                                                                                      : "edit");
    }


    // Previews and the variants board (D-149's 原地预演 and 替身方案板): what a
    // stand-in shows, above the application in slots of their own, until the
    // person (or the agent) takes one or lets it go.
    std::optional<std::map<std::string, std::string>> previewing;  // the texts a preview shows
    std::map<std::string, std::string>                  previewed;   // … and those they were made on
    std::map<std::string, std::string>                  variants;    // a variant on the board → its branch

    // The texts as they would be after these edits: `edits` [{path, text}], or one `path` and `text`.
    std::expected<std::map<std::string, std::string>, std::string> with_edits(const Value& args) {
        std::map<std::string, std::string> texts = design_texts();
        Value::List one;
        const Value* edits = args.get("edits");
        if (!edits || !edits->list())
            one.push_back(Value{}.set("path", args.get("path") ? *args.get("path") : Value{}).set("text", args.get("text") ? *args.get("text") : Value{}));
        for (const Value& edit : edits && edits->list() ? *edits->list() : one) {
            const Value* path = edit.get("path");
            const Value* text = edit.get("text");
            if (!path || !text || text->type() != Value::Type::text)
                return std::unexpected(std::string("each edit is {path, text}: a source and its whole new text"));
            if (!texts.contains(std::string(path->as_string())))
                return std::unexpected(std::format("no script or module `{}` (design.sources lists them)", path->as_string()));
            texts[std::string(path->as_string())] = std::string(text->as_string());
        }
        return texts;
    }

    // What a stand-in shows of these texts, its picture kept in the history's store.
    struct Shown {
        std::filesystem::path picture;
        Value                 changes;  // against what the person sees now
    };
    // A twin of the application (the entry makes them), or why there is none.
    std::expected<std::unique_ptr<Twin>, Failure> twin(bool design) {
        if (!player.options().twin) return std::unexpected(std::string("this host makes no twin of the application to show it in (omui dev's player does)"));
        return player.options().twin(design);
    }

    std::expected<Shown, std::string> stand_in(const std::map<std::string, std::string>& texts) {
        auto made = twin(false);
        if (!made) return std::unexpected(made.error().text());
        Twin& shown = **made;
        if (auto ran = shown.player().show(texts); !ran) return std::unexpected(std::format("the stand-in: {}", ran.error()));
        shown.settle();
        auto png = shown.png();
        if (!png) return std::unexpected(std::format("the stand-in: {}", png.error()));
        auto picture = history.keep_picture(*png);
        if (!picture) return std::unexpected(picture.error());
        semantic::Tree here(rt), there(shown.runtime());
        return Shown{std::move(*picture), semantic::changes_between(here.snapshot(), there.snapshot())};
    }

    void show_preview(const std::filesystem::path& picture, const std::filesystem::path& now = {}) {
        rt.mount("design-preview",
                 preview_view(rt.size(), picture, [this](const Value&) { (void)accept_preview(); }, [this](const Value&) { reject_preview(); }, now));
    }
    VerbResult accept_preview() {
        if (!previewing) return std::unexpected(std::string("no preview is shown (design.preview shows one)"));
        auto texts = std::move(*previewing);
        // What changed since the preview was made is kept: its own changes are put into the texts as they run.
        const auto running = design_texts();
        for (auto& [path, text] : texts) {
            const auto was = previewed.find(path);
            const auto now = running.find(path);
            if (was == previewed.end() || now == running.end() || now->second == was->second) continue;
            if (text == was->second) {
                text = now->second;
                continue;
            }
            const auto merged = omui::lang::ts::merge_places(was->second, text, now->second);
            if (!merged || !merged->conflicts.empty())
                return std::unexpected(Failure{mlibs::error::Kind::stale,
                                               std::format("`{}` has changed since the preview was made, at the places it changes; nothing is changed", path),
                                               "design.preview.reject, and make it again on the texts as they run"});
            text = merged->text;
        }
        previewing.reset();
        rt.unmount("design-preview");
        return step(apply_texts(texts), "the preview, accepted");
    }
    void reject_preview() {
        previewing.reset();
        rt.unmount("design-preview");
    }

    // The board as it is shown (its cards and brief), to fly a picked card back from.
    std::vector<Card> board_cards;
    std::string       board_brief;
    std::uint64_t     board_leaving = 0;  // the timer that takes the board away once a card has flown

    void show_board(const std::vector<Card>& cards, std::string_view brief, std::string_view flying = {}) {
        board_cards = cards;
        board_brief = std::string(brief);
        rt.mount("design-variants", board_view(rt.size(), brief, cards, [this](const std::string& name) { (void)pick_variant(name); }, flying));
    }
    // The picked card flies from the board to fill the window (the same
    // nodes, springing to their new places) while the application becomes it,
    // a switch carrying what the two share; then the board goes.
    VerbResult pick_variant(const std::string& name) {
        const auto branch = variants.find(name);
        if (branch == variants.end()) return std::unexpected(std::format("no variant `{}` on the board", name));
        auto texts = history.texts_of(branch->second);
        if (!texts) return std::unexpected(texts.error());
        variants.clear();
        show_board(board_cards, board_brief, name);
        board_leaving = rt.after(seconds(0.7 / pace), [this] {
            board_leaving = 0;
            if (variants.empty()) rt.unmount("design-variants");
        });
        return step(apply_texts(*texts, Runtime::DesignPresentation::Kind::switch_to), std::format("variant {} picked", name))
            .transform([&](Value done) { return done.set("flying", name); });
    }

    // The timeline (D-151 §2.14): shown or not, two commits being compared,
    // what the last press came to, and the commit the application shows.
    bool                     timeline_open = false, comparing = false;
    std::vector<std::string> compared;
    std::string              timeline_note;
    double                   pace = 1;  // the design steps' presentation: its time scaled (design.pace)

    // Every commit the branches reach, oldest first.
    std::vector<meng::agent::Commit> commits_in_time() const {
        std::map<std::string, meng::agent::Commit> all;
        for (const auto& [branch, head] : history.branches())
            for (meng::agent::Commit& commit : history.log(branch, 500)) all.try_emplace(commit.id, std::move(commit));
        std::vector<meng::agent::Commit> out;
        for (auto& [id, commit] : all) out.push_back(std::move(commit));
        std::ranges::sort(out, [](const meng::agent::Commit& left, const meng::agent::Commit& right) {
            return left.time != right.time ? left.time < right.time : left.id < right.id;
        });
        return out;
    }

    std::string shown_now() const { return held.shown_now(); }

    Timeline timeline_model() const {
        Timeline model;
        model.note = timeline_note.empty() ? std::string("Press a commit to see it; ◀ ▶ go through time; Compare, then two commits") : timeline_note;
        model.comparing = comparing;
        const auto in_time = commits_in_time();
        model.columns = in_time.size();
        const std::string head = history.head_branch(), shown = shown_now();
        std::map<std::string, TimelineLane> lanes;
        for (std::size_t column = 0; column < in_time.size(); ++column) {
            const meng::agent::Commit& commit = in_time[column];
            TimelineLane& lane = lanes[commit.branch];
            lane.branch = commit.branch;
            lane.head = commit.branch == head;
            lane.commits.push_back({.id = commit.id,
                                    .message = commit.message,
                                    .actor = commit.actor,
                                    .column = column,
                                    .picture = history.thumbnail(commit.id),
                                    .shown = commit.id == shown,
                                    .selected = std::ranges::contains(compared, commit.id)});
        }
        // The branch designed on first, then the rest by name.
        if (const auto designed = lanes.find(head); designed != lanes.end()) {
            model.lanes.push_back(std::move(designed->second));
            lanes.erase(designed);
        }
        for (auto& [branch, lane] : lanes) model.lanes.push_back(std::move(lane));
        return model;
    }

    void refresh_timeline() {
        if (!timeline_open) return;
        rt.mount("design-timeline",
                 timeline_view(rt.size(), timeline_model(),
                               {.open = [this](const std::string& id) { (void)see_commit(id); },
                                .select = [this](const std::string& id) { select_commit(id); },
                                .step = [this](int by) { (void)step_in_time(by); },
                                .scrub = [this](Scrub kind, std::size_t column) { scrub(kind, column); },
                                .compare =
                                    [this] {
                                        comparing = !comparing;
                                        compared.clear();
                                        timeline_note = comparing ? "Press two commits to compare them" : "";
                                        refresh_timeline();
                                    },
                                .close =
                                    [this] {
                                        timeline_open = false;
                                        rt.unmount("design-timeline");
                                    }}));
    }

    // The scrubber dragged (D-151 §2.14): every commit the pointer passes is
    // shown as it passes — the history played back, as fast as the hand goes.
    bool scrubbing = false;
    void scrub(Scrub kind, std::size_t column) {
        if (kind == Scrub::press) scrubbing = true;
        if (!scrubbing) return;  // the pointer only passing over it
        if (kind == Scrub::release) scrubbing = false;
        const auto in_time = commits_in_time();
        if (in_time.empty()) return;
        const meng::agent::Commit& reached = in_time[std::min(column, in_time.size() - 1)];
        if (reached.id != shown_now()) (void)see_commit(reached.id);
    }

    // A commit seen (the timeline's press, its steps): its texts run, the
    // branch where it was; refused while the design has changes not committed.
    std::expected<Value, std::string> see_commit(const std::string& id) {
        auto texts = history.texts_of(id);
        if (!texts) return std::unexpected(texts.error());
        const auto head = history.texts_of("HEAD");
        const std::string shown = shown_now();
        const auto now = shown.empty() ? head : history.texts_of(shown);
        if (now && *now != design_texts()) {
            timeline_note = "The design has changes not committed: commit them first (design.history.commit)";
            refresh_timeline();
            return std::unexpected(timeline_note);
        }
        auto applied = apply_texts(*texts, Runtime::DesignPresentation::Kind::switch_to);
        if (!applied) return std::unexpected(applied.error());
        stepped({});
        held.see(id);
        if (const auto commit = history.commit_of(id)) timeline_note = std::format("{} — {}", id.substr(0, 8), commit->message);
        refresh_timeline();
        return applied->set("at", id);
    }

    std::expected<Value, std::string> step_in_time(int by) {
        const auto in_time = commits_in_time();
        if (in_time.empty()) return std::unexpected(std::string("the design has no commits yet"));
        const std::string shown = shown_now();
        const auto at = std::ranges::find(in_time, shown, &meng::agent::Commit::id);
        const auto index = at == in_time.end() ? static_cast<std::ptrdiff_t>(in_time.size()) - 1 : at - in_time.begin();
        const auto next = std::clamp<std::ptrdiff_t>(index + by, 0, static_cast<std::ptrdiff_t>(in_time.size()) - 1);
        return see_commit(in_time[static_cast<std::size_t>(next)].id);
    }

    static std::string joined(const std::vector<std::string>& parts) {
        std::string out;
        for (const auto& part : parts) out += std::format("{}{}", out.empty() ? "" : "; ", part);
        return out;
    }

    void select_commit(const std::string& id) {
        if (std::ranges::contains(compared, id)) return;
        if (compared.size() == 2) compared.clear();
        compared.push_back(id);
        if (compared.size() == 2) {
            const auto before = history.texts_of(compared[0]), after = history.texts_of(compared[1]);
            std::vector<std::string> differ;
            if (before && after)
                for (const auto& [path, text] : *after)
                    if (!before->contains(path) || before->at(path) != text)
                        differ.push_back(std::format("{} from line {}", path, changed_lines(before->contains(path) ? before->at(path) : std::string(), text).get("line")->as_int()));
            timeline_note = differ.empty() ? std::format("{} and {}: the same design", compared[0].substr(0, 8), compared[1].substr(0, 8))
                                           : std::format("{} → {}: {}", compared[0].substr(0, 8), compared[1].substr(0, 8), joined(differ));
        } else {
            timeline_note = "And one more";
        }
        refresh_timeline();
    }

    // Pictures for the latest commits that have none, each in a stand-in (the timeline's thumbnails).
    std::size_t picture_commits(std::size_t at_most) {
        if (!player.options().twin) return 0;
        auto in_time = commits_in_time();
        std::size_t made = 0;
        for (auto commit = in_time.rbegin(); commit != in_time.rend() && made < at_most; ++commit) {
            if (history.thumbnail(commit->id)) continue;
            auto texts = history.texts_of(commit->id);
            if (!texts) continue;
            auto shown = stand_in(*texts);
            if (!shown) continue;
            (void)history.set_thumbnail(commit->id, shown->picture);
            ++made;
        }
        return made;
    }

    // A branch's steps as its film's script says them (D-151: a replay is edited — its pace, its shots, its words):
    // what the person or an agent changed in it is followed, a step it does not name yet is added as it would be
    // filmed, and the merged script written back, for the next edit. The film plays it frame by frame; the replay a
    // release ships (design.history.export) plays it in place.
    struct Shot {
        std::string                commit;
        std::string                caption;
        double                     seconds = 1.5;
        bool                       keep = true;
        std::optional<std::string> node;  // the camera on what was built there, framed
        std::optional<Rect>        rect;  // or on a region of the window
    };
    struct Script {
        std::string                       branch;
        std::vector<meng::agent::Commit> commits;  // oldest first, one a shot
        std::vector<Shot>                 shots;
        int                               fps = 30;
        std::filesystem::path             file;
    };
    static std::filesystem::path path_of(std::string_view text) { return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size())); }
    static double number_of(const Value& from, std::string_view key, double fallback, double low, double high) {
        const Value* given = from.get(key);
        return std::clamp(given && given->is_number() ? given->as_double() : fallback, low, high);
    }

    std::expected<Script, std::string> script_of(const Value& args) {
        Script made;
        made.branch = std::string(args.get("branch") ? args.get("branch")->as_string() : history.head_branch());
        made.commits = history.log(made.branch, 1000);
        if (made.commits.empty()) return std::unexpected(std::format("`{}` has no commits (design.history.commit, or every design step, makes them)", made.branch));
        std::ranges::reverse(made.commits);
        const std::string script_text(args.get("script") ? args.get("script")->as_string() : std::string());
        made.file = script_text.empty() ? history.directory() / "film" / std::format("{}.film.xdef.json", made.branch) : path_of(script_text);
        Value script(Value::Map{});
        if (std::ifstream in{mcpplibs::os::fs::extended(made.file), std::ios::binary}) {
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            auto read = parse_json(text);
            if (!read) return std::unexpected(std::format("{}:{}", generic_utf8(made.file), read.error().text()));
            if (const Value* film = read->get("film")) script = *film;
        }
        made.fps = static_cast<int>(number_of(script.get("fps") ? script : args, "fps", 30, 1, 60));
        const double each = number_of(args, "seconds", 1.5, 0.2, 10);
        const Value::List* written = script.get("steps") ? script.get("steps")->list() : nullptr;
        const auto& commits = made.commits;
        for (std::size_t index = 0; index < commits.size(); ++index) {
            // What the step did (the session's intent, which every step's message begins with, said once by the first).
            std::string_view said = commits[index].message;
            if (const auto dash = said.find(" — "); dash != std::string_view::npos && index > 0) said.remove_prefix(dash + std::string_view(" — ").size());
            Shot shot{.commit = commits[index].id, .caption = std::format("{}/{} · {}", index + 1, commits.size(), said), .seconds = each};
            if (written)
                for (const Value& step : *written) {
                    const std::string_view named = step.get("commit") ? step.get("commit")->as_string() : std::string_view{};
                    if (named.size() < 7 || !commits[index].id.starts_with(named)) continue;
                    if (const Value* caption = step.get("caption"); caption && caption->type() == Value::Type::text) shot.caption = caption->as_string();
                    shot.seconds = number_of(step, "seconds", each, 0.1, 30);
                    if (const Value* keep = step.get("keep")) shot.keep = keep->as_bool(true);
                    if (const Value* camera = step.get("camera"); camera && camera->map()) {
                        if (const Value* node = camera->get("node")) shot.node = std::string(node->as_string());
                        if (const Value* rect = camera->get("rect"); rect && rect->list() && rect->list()->size() == 4) {
                            const auto& r = *rect->list();
                            shot.rect = Rect{static_cast<float>(r[0].as_double()), static_cast<float>(r[1].as_double()), static_cast<float>(r[2].as_double()),
                                             static_cast<float>(r[3].as_double())};
                        }
                    }
                    break;
                }
            made.shots.push_back(std::move(shot));
        }
        Value::List steps;
        for (const Shot& shot : made.shots) {
            Value camera;  // null: the whole window
            if (shot.node) camera = Value{}.set("node", *shot.node);
            else if (shot.rect) camera = Value{}.set("rect", Value(Value::List{Value(shot.rect->x), Value(shot.rect->y), Value(shot.rect->width), Value(shot.rect->height)}));
            steps.push_back(Value{}.set("commit", shot.commit.substr(0, 12)).set("caption", shot.caption).set("seconds", shot.seconds).set("keep", shot.keep).set("camera", camera));
        }
        const Value written_back = Value(Value::Map{})
                                       .set("doc", "The film of a design branch, one step a commit: its caption, its time on screen, whether it is kept, and a camera "
                                                   "(null: the whole window; {node: a path}: what was built there, framed; {rect: [x, y, width, height]}). "
                                                   "Edit it and film again (design.film), or export the replay again (design.history.export).")
                                       .set("branch", made.branch)
                                       .set("fps", made.fps)
                                       .set("steps", Value(std::move(steps)));
        std::error_code error;
        std::filesystem::create_directories(mcpplibs::os::fs::extended(made.file.parent_path()), error);
        std::ofstream(mcpplibs::os::fs::extended(made.file), std::ios::binary) << indented_json(Value(Value::Map{}).set("film", written_back));
        return made;
    }

    // The design's history as the replay a release ships (G8, D-253; meng.agent's replay@1): the steps the film's
    // script keeps, each with every source's text then, its caption, who made it and its time on screen — what
    // generate.replay plays in place, in the application as it ships.
    std::expected<Value, std::string> export_replay(const Value& args) {
        auto script = script_of(args);
        if (!script) return std::unexpected(script.error());
        meng::agent::Replay replay{.doc = std::format("How {} was designed, step by step, on {}.", player.manifest().title.empty() ? player.manifest().id : player.manifest().title,
                                                       script->branch),
                                    .subject = player.manifest().id,
                                    .branch = script->branch};
        for (std::size_t index = 0; index < script->shots.size(); ++index) {
            const Shot& shot = script->shots[index];
            if (!shot.keep) continue;
            auto texts = history.texts_of(shot.commit);
            if (!texts) return std::unexpected(texts.error());
            // Where its maker is shown: the camera's node the script names, else the first node the step added, else the
            // first it changed (what the step said it changed when it was made).
            std::string node = shot.node.value_or("");
            if (const auto changes = parse_json(script->commits[index].changes); changes && node.empty())
                for (const std::string_view kind : {"added", "changed"})
                    if (const Value* list = changes->get(kind); node.empty() && list && list->list() && !list->list()->empty())
                        if (const Value* id = list->list()->front().get("id")) node = std::string(id->as_string());
            replay.steps.push_back(
                {.caption = shot.caption, .actor = script->commits[index].actor, .seconds = shot.seconds, .texts = std::move(*texts), .node = std::move(node)});
        }
        if (replay.steps.empty()) return std::unexpected(std::format("the film's script keeps no step of `{}` ({})", script->branch, generic_utf8(script->file)));
        const std::string out_text(args.get("out") ? args.get("out")->as_string() : std::string());
        const std::filesystem::path out = out_text.empty() ? history.directory() / std::format("{}.replay.xdef.json", script->branch) : path_of(out_text);
        const std::string text = meng::agent::write_replay(replay);
        std::error_code error;
        if (out.has_parent_path()) std::filesystem::create_directories(mcpplibs::os::fs::extended(out.parent_path()), error);
        std::ofstream(mcpplibs::os::fs::extended(out), std::ios::binary) << text;
        if (!std::filesystem::exists(mcpplibs::os::fs::extended(out))) return std::unexpected(std::format("{}: not written", generic_utf8(out)));
        return Value{}
            .set("replay", generic_utf8(out))
            .set("branch", script->branch)
            .set("steps", static_cast<std::int64_t>(replay.steps.size()))
            .set("bytes", static_cast<std::int64_t>(text.size()))
            .set("script", generic_utf8(script->file));
    }

    // The design's history as a film (D-151 §2.14, 设计回放成为作品): a
    // branch's commits from its first, each run in an unseen twin of the
    // application as a design edit runs (its presentation: written in,
    // unwritten, springing) under a caption saying what the step was, drawn
    // frame by frame; the frames (PNG) and a video description beside them,
    // which the video toolkit renders to a WebM (`mstudio design film`, or `video render`).
    // A replay filmed as the page plays it (ED5, D-151: a replay edited and exported as a work): omui's Replayer — the
    // one the application ships, which generate.replay plays — in an unseen twin of the application as it ships, its
    // clock stepped a frame at a time; after each step the scripts are awaited with the clock held, so a frame is what
    // the page draws at that moment, whatever the scripts' thread's speed. The frames (PNG) and a video description.
    std::expected<Value, std::string> film_replay(const Value& args) {
        const std::filesystem::path file = path_of(args.get("replay")->as_string());
        const auto text = read_file(file);
        if (!text) return std::unexpected(std::format("{}: no such file (a replay@1 file: design.history.export writes one)", generic_utf8(file)));
        if (auto replay = meng::agent::read_replay(*text, generic_utf8(file.filename())); !replay) return std::unexpected(replay.error());
        const player::ReplayFilmer filmer = player::replay_filmer();
        if (!filmer)
            return std::unexpected(std::string("this program films no replay: the Replayer is omui's player's to give (omui-player, mstudio-player), and this program does not"));
        const int fps = static_cast<int>(number_of(args, "fps", 30, 1, 60));
        const std::string out_text(args.get("out") ? args.get("out")->as_string() : std::string());
        std::string stem = generic_utf8(file.filename());
        if (const auto dot = stem.find('.'); dot != std::string::npos) stem.resize(dot);
        const std::filesystem::path out = out_text.empty() ? file.parent_path() / std::format("{}.film", stem) : path_of(out_text);
        std::error_code error;
        std::filesystem::remove_all(mcpplibs::os::fs::extended(out / "frames"), error);
        std::filesystem::create_directories(mcpplibs::os::fs::extended(out / "frames"), error);
        if (error) return std::unexpected(std::format("{}: {}", generic_utf8(out), error.message()));
        auto made = twin(false);
        if (!made) return std::unexpected(made.error().text());
        Twin& page = **made;
        auto frames = filmer(page, *text, fps, [&](std::size_t frame, const mrender::raster::Surface& picture) {
            return write_picture(out / "frames" / std::format("{:05}.png", frame), picture);
        });
        if (!frames) return std::unexpected(frames.error());
        const Size window = page.runtime().size();
        const auto description = out / "design.video.xdef.json";
        const Value video = Value(Value::Map{})
                                .set("doc", std::format("The replay {} as the page plays it.", generic_utf8(file.filename())))
                                .set("width", static_cast<int>(window.width))
                                .set("height", static_cast<int>(window.height))
                                .set("fps", fps)
                                .set("frames", static_cast<std::int64_t>(*frames))
                                .set("from", Value(Value::Map{}).set("png", "frames/{:05}.png"));
        std::ofstream(mcpplibs::os::fs::extended(description), std::ios::binary) << indented_json(Value(Value::Map{}).set("$format", "video@1").set("video", video));
        return Value{}
            .set("replay", generic_utf8(file))
            .set("frames", static_cast<double>(*frames))
            .set("fps", static_cast<double>(fps))
            .set("out", generic_utf8(out))
            .set("description", generic_utf8(description));
    }

    std::expected<Value, std::string> film(const Value& args) {
        if (const Value* replay = args.get("replay"); replay && !replay->as_string().empty()) return film_replay(args);
        auto script = script_of(args);
        if (!script) return std::unexpected(script.error());
        const std::string& branch = script->branch;
        const auto& commits = script->commits;
        const auto& shots = script->shots;
        const int fps = script->fps;
        const std::filesystem::path& script_file = script->file;
        const std::string out_text(args.get("out") ? args.get("out")->as_string() : std::string());
        const std::filesystem::path out = out_text.empty() ? history.directory() / "film" / branch : path_of(out_text);

        std::error_code error;
        std::filesystem::remove_all(mcpplibs::os::fs::extended(out / "frames"), error);
        std::filesystem::create_directories(mcpplibs::os::fs::extended(out / "frames"), error);
        if (error) return std::unexpected(std::format("{}: {}", generic_utf8(out), error.message()));

        // The twin: the application again, unseen, designing as the person's does.
        auto made = twin(true);
        if (!made) return std::unexpected(made.error().text());
        Twin& shown = **made;
        const Size window = shown.runtime().size();
        const Rect whole{0, 0, window.width, window.height};
        Look looking = look_at(whole, window);  // where the camera was when the last shot ended
        std::size_t frame = 0, steps_filmed = 0;
        double at = shown.time().count();
        for (std::size_t index = 0; index < shots.size(); ++index) {
            const Shot& shot = shots[index];
            auto texts = history.texts_of(commits[index].id);
            if (!texts) return std::unexpected(texts.error());
            // A step left out is still run (the next builds on it), not filmed.
            if (auto ran = shown.player().show(*texts); !ran) return std::unexpected(std::format("{}: {}", commits[index].id.substr(0, 8), ran.error()));
            shown.settle();
            if (!shot.keep) continue;
            ++steps_filmed;
            // Where the camera goes: the node framed with a margin, a region, or the whole window.
            Rect target = whole;
            if (shot.rect) target = *shot.rect;
            else if (shot.node) {
                const NodeId framed = shown.runtime().reveal(*shot.node);
                if (!shown.runtime().valid(framed)) return std::unexpected(std::format("the camera's node {} is not in step {}", *shot.node, index + 1));
                const Rect box = shown.runtime().ink_bounds(framed);  // what it draws: a stretched text's words
                constexpr float margin = 16;
                target = {box.x - margin, box.y - margin, box.width + 2 * margin, box.height + 2 * margin};
            }
            const Look next = look_at(target, window);
            CutFrames pictures(shown, shot_cut(window, fps, std::llround(shot.seconds * fps), looking, next, commits[index].id, shot.caption), {fps, 1}, "design-caption",
                               [&](const hanim::timeline::Moment& moment, double) -> std::expected<void, std::string> {
                                   shown.runtime().mount("design-caption", film_caption(window, std::string(moment.words), moment.words_level));
                                   at += 1.0 / fps;
                                   shown.step(seconds(at));
                                   return {};
                               });
            for (std::size_t step = 0; step < pictures.count(); ++step, ++frame) {
                auto picture = pictures.frame(step);
                if (!picture) return std::unexpected(picture.error());
                if (auto kept = write_picture(out / "frames" / std::format("{:05}.png", frame), **picture); !kept) return std::unexpected(kept.error());
            }
            looking = next;
        }
        // The description the video toolkit reads (meng.video): the frames, at their rate.
        const auto description = out / "design.video.xdef.json";
        const Value video = Value(Value::Map{})
                                .set("doc", std::format("The design of {} on {}: {} steps.", player.manifest().id, branch, steps_filmed))
                                .set("width", static_cast<int>(window.width))
                                .set("height", static_cast<int>(window.height))
                                .set("fps", fps)
                                .set("frames", static_cast<std::int64_t>(frame))
                                .set("from", Value(Value::Map{}).set("png", "frames/{:05}.png"));
        std::ofstream(mcpplibs::os::fs::extended(description), std::ios::binary) << indented_json(Value(Value::Map{}).set("$format", "video@1").set("video", video));
        return Value{}
            .set("branch", branch)
            .set("steps", static_cast<double>(steps_filmed))
            .set("frames", static_cast<double>(frame))
            .set("fps", static_cast<double>(fps))
            .set("description", generic_utf8(description))
            .set("script", generic_utf8(script_file));
    }

    // The design's history as a show (FE4; the presentation design's §4.2, D-282): the facts are measured here, the
    // decisions are hanim's. Each step the film's script keeps is run in an unseen twin and settled; its beat is what
    // it changed from the step kept before it — the regions of the picture whose pixels differ (in the window's
    // logical pixels, a region weighing the pixels that differ in it), its nodes by what happened to them (added,
    // removed, their words changed, their place changed, anything else) and its caption. The first step changes the
    // whole picture. hanim::timeline::direct makes the show of them under the design's rules (`<branch>.direction
    // .xdef.json` beside the film's script, when there is one; every default otherwise), written as a timeline.
    std::expected<Value, std::string> show(const Value& args) {
        const bool pace = args.get("pace") && args.get("pace")->as_bool(false);
        if (pace && !(args.get("replay") && !args.get("replay")->as_string().empty()))
            return std::unexpected("`pace` writes a replay's steps: name the replay (`replay`)");
        // The steps: the film's script over the branch's commits, or a replay as a release ships it (`replay`: its
        // steps' texts and captions, every one kept; what a page plays in place).
        struct Step {
            std::string                        label;  // what a failure names
            std::map<std::string, std::string> texts;
            std::string                        caption;
            bool                               keep = true;
        };
        std::vector<Step> steps;
        std::optional<meng::agent::Replay> replay_read;  // the replay measured, when it is one (paced back into it)
        std::filesystem::path replay_file;
        std::string branch;
        std::filesystem::path beside;  // where the rules and the timeline go by default
        std::string script_named;      // what answers name as the steps' source
        if (const Value* named = args.get("replay"); named && !named->as_string().empty()) {
            const std::filesystem::path file = path_of(named->as_string());
            std::ifstream in{mcpplibs::os::fs::extended(file), std::ios::binary};
            if (!in) return std::unexpected(std::format("{}: no such file (a replay@1 file: design.history.export writes one)", named->as_string()));
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            auto replay = meng::agent::read_replay(text, generic_utf8(file));
            if (!replay) return std::unexpected(replay.error());
            branch = replay->branch.empty() ? std::string("main") : replay->branch;
            beside = file.parent_path();
            script_named = generic_utf8(file);
            for (std::size_t index = 0; index < replay->steps.size(); ++index)
                steps.push_back({std::format("step {}", index + 1), replay->steps[index].texts, replay->steps[index].caption});
            replay_read = std::move(*replay);
            replay_file = file;
        } else {
            auto script = script_of(args);
            if (!script) return std::unexpected(script.error());
            branch = script->branch;
            beside = history.directory() / "film";
            script_named = generic_utf8(script->file);
            for (std::size_t index = 0; index < script->shots.size(); ++index) {
                auto texts = history.texts_of(script->commits[index].id);
                if (!texts) return std::unexpected(texts.error());
                steps.push_back({script->commits[index].id.substr(0, 8), std::move(*texts), script->shots[index].caption, script->shots[index].keep});
            }
        }
        auto made = twin(false);
        if (!made) return std::unexpected(made.error().text());
        Twin& shown = **made;
        const Size window = shown.runtime().size();
        const double scale = std::max(0.25f, shown.runtime().scale());
        std::vector<hanim::timeline::Beat> beats;
        std::optional<mrender::raster::Surface> picture;  // the step kept before, as drawn
        std::optional<semantic::Snapshot> nodes;          // and its nodes
        const Runtime::DesignPresentation presentation = shown.runtime().design_presentation();
        for (const Step& step : steps) {
            // A step left out is still run (the next builds on it); what it changed is the next kept step's.
            // Presented as a show plays it (an edit at its own pace, its changes too: generate.replay): how long it is
            // seen to move — from the change to the last frame that differs from the one before — is what a player
            // paces its beat by. The scripts run with the clock held, so the time is the presentation's alone.
            shown.runtime().set_design_presentation({Runtime::DesignPresentation::Kind::edit, 1.0, true});
            shown.runtime().present_design();
            if (auto ran = shown.player().show(step.texts); !ran) return std::unexpected(std::format("{}: {}", step.label, ran.error()));
            shown.wait_scripts();
            double moving = 0;
            {
                const double began = shown.time().count();
                mrender::raster::Surface before = shown.pixels();
                for (int frame = 0; frame < 60 * 10; ++frame) {  // at most ten seconds; it rests after half of one unmoved
                    shown.step();
                    const mrender::raster::Surface& now = shown.pixels();
                    const double at = shown.time().count() - began;
                    if (!mrender::raster::changed_regions(before, now).empty()) moving = at;
                    else if (at - moving > 0.5) break;
                    before = now;
                }
            }
            shown.runtime().set_design_presentation(presentation);
            shown.settle();
            if (!step.keep) continue;
            semantic::Tree tree(shown.runtime());
            semantic::Snapshot now = tree.snapshot();
            hanim::timeline::Beat beat{.source = std::format("design:{}#{}", branch, beats.size() + 1), .caption = step.caption, .moving = moving};
            if (!picture) {
                beat.regions.push_back({0, 0, window.width, window.height});
                beat.appeared = static_cast<std::uint32_t>(now.nodes.size());
            } else {
                for (const mrender::raster::ChangedRegion& region : mrender::raster::changed_regions(*picture, shown.pixels()))
                    beat.regions.push_back({region.x / scale, region.y / scale, region.width / scale, region.height / scale, static_cast<double>(region.pixels)});
                const Value changes = semantic::changes_between(*nodes, now);
                const auto count = [&](std::string_view kind) {
                    const Value* list = changes.get(kind);
                    return list && list->list() ? static_cast<std::uint32_t>(list->list()->size()) : 0u;
                };
                beat.appeared = count("added");
                beat.removed = count("removed");
                std::set<std::string, std::less<>> changed;
                if (const Value* list = changes.get("changed"); list && list->list())
                    for (const Value& node : *list->list()) {
                        changed.emplace(node.get("id")->as_string());
                        const Value* fields = node.get("fields");
                        const bool words = fields && (fields->get("name") || fields->get("value") || fields->get("description"));
                        ++(words ? beat.retexted : beat.restyled);
                    }
                // A node in both whose box moved, with nothing else said of it: moved.
                std::map<std::string_view, const spec::SemanticNode*> was;
                for (const auto& node : nodes->nodes)
                    if (node.bounds) was.emplace(node.id, &node);
                for (const auto& node : now.nodes)
                    if (const auto there = was.find(node.id); there != was.end() && node.bounds && !changed.contains(node.id) && !(node.bounds == there->second->bounds))
                        ++beat.moved;
            }
            picture = shown.pixels();
            nodes = std::move(now);
            beats.push_back(std::move(beat));
        }
        if (beats.empty()) return std::unexpected(std::format("no step of `{}` is kept ({})", branch, script_named));
        // The rules: the design's own, else every default.
        const std::string rules_text(args.get("direction") ? args.get("direction")->as_string() : std::string());
        const std::filesystem::path rules_file =
            rules_text.empty() ? beside / std::format("{}.direction.xdef.json", branch) : path_of(rules_text);
        hanim::timeline::Direction rules;
        if (std::ifstream in{mcpplibs::os::fs::extended(rules_file), std::ios::binary}) {
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            auto read = hanim::timeline::read_direction(text, generic_utf8(rules_file));
            if (!read) return std::unexpected(read.error().front().text());
            rules = *read;
        } else if (!rules_text.empty()) {
            return std::unexpected(std::format("{}: no such file (a direction@1 file; leave `direction` out for the defaults)", rules_text));
        }
        hanim::timeline::Timeline timeline =
            hanim::timeline::direct(beats, static_cast<std::int32_t>(std::lround(window.width)), static_cast<std::int32_t>(std::lround(window.height)), rules);
        timeline.name = std::format("{} — {}", player.manifest().title.empty() ? player.manifest().id : player.manifest().title, branch);
        const std::string out_text(args.get("out") ? args.get("out")->as_string() : std::string());
        const std::filesystem::path out = out_text.empty() ? beside / std::format("{}.show.timeline.xdef.json", branch) : path_of(out_text);
        std::error_code error;
        if (out.has_parent_path()) std::filesystem::create_directories(mcpplibs::os::fs::extended(out.parent_path()), error);
        std::ofstream(mcpplibs::os::fs::extended(out), std::ios::binary) << hanim::timeline::write_timeline(timeline);
        if (!std::filesystem::exists(mcpplibs::os::fs::extended(out))) return std::unexpected(std::format("{}: not written", generic_utf8(out)));
        // Paced (`pace`, a replay's): each step's time on screen is its beat's length — what a page that plays the
        // replay in place (generate.replay) goes by.
        if (pace) {
            const auto& clips = timeline.tracks.front().clips;
            for (std::size_t index = 0; index < replay_read->steps.size() && index < clips.size(); ++index)
                replay_read->steps[index].seconds = std::round(mlibs::time::to_seconds(clips[index].length) * 1000) / 1000;
            std::ofstream(mcpplibs::os::fs::extended(replay_file), std::ios::binary) << meng::agent::write_replay(*replay_read);
        }
        // What the show is: its beats, how long, how much of it shows a change, how often the camera moves.
        std::size_t still = 0;
        for (const auto& beat : beats) still += beat.regions.empty() ? 1 : 0;
        const auto& camera = *std::ranges::find(timeline.tracks, "camera", &hanim::timeline::Track::name);
        const std::size_t moves = camera.clips.empty() ? 0 : (camera.clips.front().properties.front().keys.keys().size() - 1) / 2;
        Value::List lengths;
        for (const auto& clip : timeline.tracks.front().clips) lengths.push_back(Value(mlibs::time::to_seconds(clip.length)));
        // What the director was given, a beat each: the share of the picture its regions cover, their bounds, its nodes.
        Value::List seen;
        for (const auto& beat : beats) {
            double area = 0, left = window.width, top = window.height, right = 0, bottom = 0;
            for (const auto& region : beat.regions) {
                area += region.width * region.height;
                left = std::min(left, region.x), top = std::min(top, region.y);
                right = std::max(right, region.x + region.width), bottom = std::max(bottom, region.y + region.height);
            }
            Value one = Value{}
                            .set("share", std::round(std::min(1.0, area / (window.width * window.height)) * 10000) / 10000)
                            .set("regions", static_cast<std::int64_t>(beat.regions.size()))
                            .set("moving", std::round(beat.moving * 1000) / 1000)
                            .set("nodes", Value{}.set("appeared", beat.appeared).set("removed", beat.removed).set("words", beat.retexted).set("moved", beat.moved).set("other", beat.restyled));
            if (!beat.regions.empty()) one.set("bounds", Value(Value::List{Value(left), Value(top), Value(right - left), Value(bottom - top)}));
            seen.push_back(std::move(one));
        }
        return Value{}
            .set("timeline", generic_utf8(out))
            .set("branch", branch)
            .set("beats", static_cast<std::int64_t>(beats.size()))
            .set("still", static_cast<std::int64_t>(still))
            .set("seconds", mlibs::time::to_seconds(timeline.duration()))
            .set("lengths", Value(std::move(lengths)))
            .set("seen", Value(std::move(seen)))
            .set("moves", static_cast<std::int64_t>(moves))
            .set("rules", std::filesystem::exists(mcpplibs::os::fs::extended(rules_file)) ? Value(generic_utf8(rules_file)) : Value("defaults"))
            .set("steps_from", script_named)
            .set("paced", pace);
    }

    // A motion measured (design.expect's `motion`, §2.12.4): the action done
    // in a twin of the design as it runs, then the node's drawn box sampled
    // every 1/120 s until it rests — where it went from and to, when it
    // settled (within 1% of where it ended, for good), how far it sprang past.
    struct Measured {
        double from = 0, to = 0, settle_ms = 0, overshoot = 0;
    };
    std::expected<Measured, std::string> measure(const Motion& motion) {
        auto made = twin(false);
        if (!made) return std::unexpected(made.error().text());
        Twin& shown = **made;
        if (auto ran = shown.player().show(design_texts()); !ran) return std::unexpected(ran.error().text());
        shown.settle();
        Runtime& there = shown.runtime();
        const auto value = [&]() -> std::optional<double> {
            const NodeId node = there.reveal(motion.node);
            if (!there.valid(node)) return std::nullopt;
            const Rect box = there.drawn_bounds(node);
            if (motion.measure == "width") return box.width;
            if (motion.measure == "x") return box.x;
            if (motion.measure == "y") return box.y;
            return box.height;
        };
        const auto first = value();
        if (!first) return std::unexpected(std::format("no node {} to measure", motion.node));
        Invocation as;
        as.actor = {"person", "check", {}};
        as.args = motion.args;
        semantic::Tree tree(there);
        if (const Envelope done = tree.act(motion.act_node, motion.action, as); done.exit_code().value_or(1) != 0)
            return std::unexpected(std::format("{} {}: {}", motion.act_node, motion.action, done.ndjson()));
        constexpr int rate = 120, longest = 3 * rate;
        const double start = shown.time().count();
        std::vector<std::pair<double, double>> samples;  // ms after the action, the value
        for (int frame = 1; frame <= longest; ++frame) {
            shown.step(seconds(start + static_cast<double>(frame) / rate));
            if (const auto now = value()) samples.emplace_back(frame * 1000.0 / rate, *now);
        }
        if (samples.empty()) return std::unexpected(std::format("{} went away", motion.node));
        Measured measured{.from = *first, .to = samples.back().second};
        const double span = std::abs(measured.to - measured.from);
        if (span < 0.5) return measured;  // it did not move
        const double band = std::max(0.5, span * 0.01), toward = measured.to > measured.from ? 1.0 : -1.0;
        for (const auto& [at, now] : samples) {
            if (std::abs(now - measured.to) > band) measured.settle_ms = at;
            measured.overshoot = std::max(measured.overshoot, (now - measured.to) * toward / span);
        }
        return measured;
    }

    // What a motion came to, said with what was expected of it.
    Value motion_result(const Expectation& expected) {
        Value one = Value{}.set("say", expected.say);
        auto measured = measure(*expected.motion);
        if (!measured) return one.set("holds", false).set("why", measured.error());
        const Motion& motion = *expected.motion;
        const bool in_time = !motion.within_ms || (measured->settle_ms >= motion.within_ms->first && measured->settle_ms <= motion.within_ms->second);
        const bool sprang = !motion.overshoot || measured->overshoot <= *motion.overshoot + 1e-9;
        std::string said = std::format("{} {:.0f} → {:.0f} px in {:.0f} ms", motion.measure, measured->from, measured->to, measured->settle_ms);
        if (motion.within_ms) said += std::format(" ({} {:.0f}–{:.0f} ms)", in_time ? "within" : "not within", motion.within_ms->first, motion.within_ms->second);
        said += std::format(", overshoot {:.0f}%", measured->overshoot * 100);
        if (motion.overshoot) said += std::format(" ({} {:.0f}%)", sprang ? "at most" : "more than", *motion.overshoot * 100);
        return one.set("holds", in_time && sprang)
            .set("measured", Value{}
                                 .set("from", measured->from)
                                 .set("to", measured->to)
                                 .set("settle_ms", measured->settle_ms)
                                 .set("overshoot", measured->overshoot))
            .set("why", said);
    }

    // Where a script built a node: its path as design.sources names it, line and column.
    struct Place {
        std::string path;
        std::uint32_t line = 0, column = 0;
    };
    std::expected<Place, std::string> place_of(std::string_view node) const { return place_of(node, rt, player); }
    std::expected<Place, std::string> place_of(std::string_view node, Runtime& at, Player& in) const {
        const NodeId id = at.reveal(node);
        if (!at.valid(id)) return std::unexpected(std::format("no node `{}`", node));
        // file:line:column, the file as the script ran it
        const std::string_view built = at.built_at(id);
        const auto column_at = built.rfind(':'), line_at = column_at == std::string_view::npos ? column_at : built.rfind(':', column_at - 1);
        if (line_at == std::string_view::npos) return std::unexpected(std::format("`{}` was not built by a script (or not in development mode)", node));
        const std::string_view file = built.substr(0, line_at);
        Place place{in.source_name(std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(file.data()), file.size())))};
        (void)std::from_chars(built.data() + line_at + 1, built.data() + column_at, place.line);
        (void)std::from_chars(built.data() + column_at + 1, built.data() + built.size(), place.column);
        return place;
    }

    // What a structured operation makes of the call that built a node, by its language's editor.
    using Rewrite = std::function<std::expected<std::string, Failure>(const Language&, std::string_view, const Place&)>;
    static Rewrite setting(Value properties) {
        return [properties](const Language& language, std::string_view text, const Place& place) -> std::expected<std::string, Failure> {
            if (!language.edit.set) return std::unexpected(std::format("{} has no structured edits: use design.edit", language.name));
            std::string now(text);
            for (const auto& [name, value] : *properties.map()) {
                const std::string code = value.json();
                auto next = language.edit.set(now, place.line, place.column, name,
                                              value.type() == Value::Type::null ? std::nullopt : std::optional<std::string_view>(code));
                if (!next) return next;
                now = std::move(*next);
            }
            return now;
        };
    }
    static Rewrite inserting(std::string code, std::optional<std::size_t> index) {
        return [code, index](const Language& language, std::string_view text, const Place& place) -> std::expected<std::string, Failure> {
            if (!language.edit.insert) return std::unexpected(std::format("{} has no structured edits: use design.edit", language.name));
            return language.edit.insert(text, place.line, place.column, code, index);
        };
    }
    static Rewrite removing() {
        return [](const Language& language, std::string_view text, const Place& place) -> std::expected<std::string, Failure> {
            if (!language.edit.remove) return std::unexpected(std::format("{} has no structured edits: use design.edit", language.name));
            return language.edit.remove(text, place.line, place.column);
        };
    }
    // The source that built `node`, rewritten: its path and new text.
    std::expected<std::pair<std::string, std::string>, Failure> rewritten(std::string_view node, const Rewrite& change, Runtime& at,
                                                                          Player& in) {
        auto place = place_of(node, at, in);
        if (!place) return std::unexpected(place.error());
        const Language* language = in.language_of(place->path);
        if (!language) return std::unexpected(std::format("`{}` was built by {}, which is not one of the application's sources", node, place->path));
        const auto text = in.text(place->path);
        if (!text) return std::unexpected(std::format("{} cannot be read", place->path));
        auto changed = change(*language, *text, *place);
        if (!changed) return std::unexpected(Failure{changed.error().kind, std::format("{}:{}: {}", place->path, place->line, changed.error().message)});
        return std::pair{place->path, std::move(*changed)};
    }
    // A structured operation: placed (D-488), run as design.edit runs it, and answered with the lines it changed.
    VerbResult structured(std::string_view node, const Rewrite& change) {
        auto made = rewritten(node, change, rt, player);
        if (!made) return std::unexpected(made.error());
        const auto& [path, changed] = *made;
        const std::string text = player.text(path).value_or(std::string());
        const auto by = rt.current_invocation();
        const std::string who = participant();
        const auto placed = known.upon(who, path, text, places_between(text, changed), by_person(who) || (by && truthy(by->args.get("over"))),
                                       rt.now().count());
        if (!placed) return std::unexpected(stale(placed.error()));
        if (auto allowed = may_write(path, text, changed); !allowed) return std::unexpected(allowed.error());
        auto done = edit_source(path, changed, std::format("changed {}", node));
        if (!done) return std::unexpected(done.error());
        done->set("path", path).set("source", changed_lines(text, changed));
        insisted(*done, path, changed, *placed);
        return done;
    }

    // design.edit, and a batch's edit step: the text placed among what others changed (D-488), tried where two made it,
    // and run.
    VerbResult edit_text(const Value& args, const std::string& what) {
        const std::string path(args.get("path") ? args.get("path")->as_string() : "");
        const std::optional<std::string> there = player.text(path);
        const std::string before = there.value_or(std::string());
        // The whole new text, or one stretch of the script there is.
        const Value *text = args.get("text"), *find = args.get("find"), *put = args.get("put");
        std::string after;
        std::optional<std::string> sent;  // a whole text, as it was sent
        bool merged = false;
        std::vector<Texts::Clash> over_others;
        if (find || put) {
            const auto words = [](const Value* value) { return value && value->type() == Value::Type::text; };
            if (!words(find) || !words(put) || !there) return std::unexpected(std::string("`find` and `put`, both strings, change one stretch of the script at `path`, which is there"));
            auto made = meng::agent::with_stretch(before, find->as_string(), put->as_string());
            if (!made) return std::unexpected(std::format("`{}`: {}", path, made.error()));
            after = std::move(*made);
        } else if (text && text->type() == Value::Type::text) {
            after = text->as_string();
            // Made from a text that is another by now: merged by lines, or refused; nothing of another's written over.
            if (there) {
                const Value* from = args.get("from");
                const std::string who = participant();
                auto over = known.over(who, path, after,
                                       from && from->type() == Value::Type::text && !from->as_string().empty() ? std::optional(from->as_string()) : std::nullopt, before,
                                       by_person(who) || truthy(args.get("over")), rt.now().count());
                if (!over) return std::unexpected(stale(over.error()));
                sent = std::move(after);
                after = std::move(over->text);
                merged = over->merged;
                over_others = std::move(over->insisted);
            }
        } else {
            return std::unexpected(std::string("the new text is `text`, a string — or one stretch of it, `find` and `put`"));
        }
        if (there) {
            if (auto allowed = may_write(path, before, after); !allowed) return std::unexpected(allowed.error());
        }
        if (merged) {
            if (auto tried = merged_holds(path, *sent, after); !tried) return std::unexpected(tried.error());
        }
        writing_whole = sent.has_value();
        auto done = step(edit_source(path, after, std::format("edited {}", path)), what.empty() ? std::format("edit {}", path) : what);
        writing_whole = false;
        if (!done && merged) {
            const auto other = known.another(participant(), path);
            done.error().message = std::format("`{}`: merged with {}'s change: {}", path, other ? other->who : std::string("another"), done.error().message);
        }
        if (!done) return done;
        insisted(*done, path, after, over_others);
        // What the asker has now: what it sent (merged, the running text is another, which it has not read).
        if (sent) known.had(participant(), path, *sent);
        done->set("source", changed_lines(before, after));
        done->set("hash", meng::agent::source_hash(player.text(path).value_or(std::string())));
        if (merged) done->set("merged", true);
        return done;
    }

    static std::string word_of(const Value* from, std::string_view key) {
        const Value* v = from ? from->get(key) : nullptr;
        return v && v->type() == Value::Type::text ? std::string(v->as_string()) : std::string();
    }
    // What a step that is a structured operation changes, and how; none: it is not one.
    static std::optional<std::expected<std::pair<std::string, Rewrite>, Failure>> rewrite_of(const Value& one) {
        if (const Value* set = one.get("set")) {
            const Value* props = set->get("props");
            if (!props || !props->map() || props->map()->empty()) return std::unexpected(Failure{std::string("a set is {node, props}")});
            return std::pair{word_of(set, "node"), setting(*props)};
        }
        if (const Value* insert = one.get("insert")) {
            std::optional<std::size_t> index;
            if (const Value* i = insert->get("index"); i && i->is_number() && i->as_double() >= 0) index = static_cast<std::size_t>(i->as_double());
            return std::pair{word_of(insert, "parent"), inserting(word_of(insert, "code"), index)};
        }
        if (const Value* remove = one.get("remove")) return std::pair{word_of(remove, "node"), removing()};
        return std::nullopt;
    }
    // One step of design.steps as a source's new text, against the application `in` as it is now; `whole`: an edit that
    // sends a text whole, which is merged as design.edit merges it.
    std::expected<std::pair<std::string, std::string>, Failure> composed(const Value& one, bool insist, bool& whole, Runtime& at, Player& in) {
        whole = false;
        if (const Value* edit = one.get("edit")) {
            const std::string path = word_of(edit, "path");
            const auto there = in.text(path);
            if (const Value* text = edit->get("text"); text && text->type() == Value::Type::text) {
                whole = true;
                const std::string sent(text->as_string());
                if (!there) return std::pair{path, sent};
                const std::string from = word_of(edit, "from");
                auto over = known.over(participant(), path, sent, from.empty() ? std::nullopt : std::optional<std::string_view>(from), *there,
                                       insist || truthy(edit->get("over")), rt.now().count());
                if (!over) return std::unexpected(stale(over.error()));
                if (over->merged)
                    if (auto tried = merged_holds(path, sent, over->text); !tried) return std::unexpected(tried.error());
                return std::pair{path, std::move(over->text)};
            }
            const Value *find = edit->get("find"), *put = edit->get("put");
            if (!there || !find || !put) return std::unexpected(Failure{std::string("an edit is {path, text}, or {path, find, put} of a script there is")});
            auto made = meng::agent::with_stretch(*there, find->as_string(), put->as_string());
            if (!made) return std::unexpected(Failure{std::format("`{}`: {}", path, made.error())});
            return std::pair{path, std::move(*made)};
        }
        if (auto operation = rewrite_of(one)) {
            if (!*operation) return std::unexpected(operation->error());
            return rewritten((*operation)->first, (*operation)->second, at, in);
        }
        return std::unexpected(Failure{std::string("a step is one of edit, set, insert or remove")});
    }

    // design.steps (LD3, D-471): all tried in a twin and placed first — one that does not hold refuses all, nothing
    // changed — then all in effect at once, each the write its own verb makes and a commit each, shown step by step.
    VerbResult steps_made(const Value& args) {
        const Value* given = args.get("steps");
        if (!given || !given->list() || given->list()->empty())
            return std::unexpected(std::string("design.steps takes `steps`: a list of {say?, edit | set | insert | remove}"));
        const std::string who = participant();
        const bool insist = by_person(who) || truthy(args.get("over"));
        auto made = twin(true);
        if (!made) return std::unexpected(made.error());
        Twin& tried = **made;
        for (const Player::Source& source : player.sources())
            if (const auto now = player.text(source.path); now && tried.player().text(source.path) != now)
                if (auto done = tried.player().edit(source.path, *now); !done) return std::unexpected(done.error());
        const auto refused = [](std::size_t step, const Failure& why) {
            return std::unexpected(Failure{why.kind, std::format("step {}: {}", step, why.message), "nothing was changed"});
        };
        std::map<std::string, bool> changed;  // path → a step sends it whole, its placing already asked
        const std::size_t count = given->list()->size();
        for (std::size_t k = 0; k < count; ++k) {
            bool whole = false;
            auto next = composed((*given->list())[k], insist, whole, tried.runtime(), tried.player());
            if (!next) return refused(k + 1, next.error());
            if (auto done = tried.player().edit(next->first, next->second); !done) return refused(k + 1, done.error());
            changed[next->first] |= whole;
        }
        // What the batch as a whole writes, over what runs: no place another changed or holds.
        for (const auto& [path, whole] : changed) {
            const auto now = player.text(path), after = tried.player().text(path);
            if (!now || !after || *now == *after) continue;
            if (!whole)
                if (auto placed = known.upon(who, path, *now, places_between(*now, *after), insist, rt.now().count()); !placed)
                    return std::unexpected(stale(placed.error()));
            if (auto allowed = may_write(path, *now, *after); !allowed) return std::unexpected(allowed.error());
        }
        ++changes_made;
        Value::List out;
        for (std::size_t k = 0; k < count; ++k) {
            const Value& one = (*given->list())[k];
            const Value* say = one.get("say");
            saying = say ? *say : Value(std::string());
            step_of = static_cast<std::uint32_t>(k + 1);
            const std::string what = std::format("step {} of {}", k + 1, count);
            VerbResult done = std::unexpected(std::string());
            if (const Value* edit = one.get("edit")) {
                Value with = *edit;
                if (insist) with.set("over", true);
                done = edit_text(with, what);
            } else if (auto operation = rewrite_of(one); operation && *operation) {
                done = step(structured((*operation)->first, (*operation)->second), what);
            }
            step_of.reset();
            saying.reset();
            if (!done)
                return std::unexpected(Failure{done.error().kind, std::format("step {}: {}", k + 1, done.error().message),
                                               k == 0 ? std::string("nothing was changed") : std::format("the {} steps before it are in effect", k)});
            out.push_back(std::move(*done));
        }
        return Value{}.set("steps", Value(std::move(out))).set("unshown", static_cast<double>(rt.unshown().places));
    }

    void verbs() {
        // Each verb as Live Design's catalog declares it (design.ops.xdef.ts);
        // the timeline, when it is shown, follows what the history's verbs did.
        auto add = [&](std::string_view name, VerbFn fn) {
            const auto entry = std::ranges::find(ops::catalog, name, [](const auto& op) { return op.operation.name; });
            if (entry == ops::catalog.end()) return log.warn("design: {} is not in the catalog", name);
            if (name.starts_with("design.history.") || name.starts_with("design.variants"))
                fn = [this, inner = std::move(fn)](const Value& args) -> VerbResult {
                    auto done = inner(args);
                    // What a history's verb changed is a step too, kept with the commit it made, where it made one.
                    const Value* made = done ? done->get("commit") : nullptr;
                    const Value* id = made && made->map() ? made->get("id") : made;
                    stepped(id && id->type() == Value::Type::text ? std::string(id->as_string()) : std::string());
                    refresh_timeline();
                    return done;
                };
            fn = [this, inner = std::move(fn)](const Value& args) -> VerbResult {
                const std::string who = participant();
                checks.asked();
                auto done = inner(args);
                // What its asker is told with this answer.
                if (const auto news = told.find(who); done && news != told.end() && done->map()) {
                    done->set("told", Value(std::move(news->second)));
                    told.erase(news);
                }
                return done;
            };
            if (auto r = rt.verbs().add(agent::verb_of(*entry), std::move(fn)); !r) log.warn("design: {}", r.error());
            else added.emplace_back(name);
        };
        add("design.sources", [this](const Value&) -> VerbResult {
            Value::List scripts, modules;
            for (const Player::Source& source : player.sources()) {
                const auto text = player.text(source.path);
                if (text) known.had(participant(), source.path, *text);
                Value one = Value{}
                                .set("path", source.path)
                                .set("text", text ? *text : std::string())
                                .set("hash", meng::agent::source_hash(text ? *text : std::string()))
                                .set("edited", source.edited);
                if (source.imported_by.empty()) scripts.push_back(one.set("language", source.language));
                else modules.push_back(one.set("imported_by", source.imported_by));
            }
            return Value{}.set("scripts", Value(std::move(scripts))).set("modules", Value(std::move(modules)));
        });
        add("design.api", [this](const Value&) -> VerbResult {
            std::string catalog;
            (void)abi::omuiCatalog(player.handle(), collect, &catalog);
            Value languages(Value::Map{});
            for (const Player::Source& source : player.sources())
                if (const Language* language = player.language_of(source.path); language && language->describe && !languages.get(language->name))
                    languages.set(language->name, language->describe(catalog));
            if (languages.map()->empty()) return std::unexpected(std::string("no script language here describes its API"));
            return Value{}.set("languages", std::move(languages));
        });
        add("design.locate", [this](const Value& args) -> VerbResult {
            if (const Value* node = args.get("node")) {
                auto place = place_of(node->as_string());
                if (!place) return std::unexpected(place.error());
                Value answer = Value{}
                                   .set("node", rt.path(rt.reveal(node->as_string())))
                                   .set("path", place->path)
                                   .set("line", static_cast<double>(place->line))
                                   .set("column", static_cast<double>(place->column));
                if (const auto text = player.text(place->path)) {
                    std::string_view rest = *text;
                    for (std::uint32_t skipped = 1; skipped < place->line && rest.contains('\n'); ++skipped) rest.remove_prefix(rest.find('\n') + 1);
                    answer.set("text", std::string(rest.substr(0, rest.find('\n'))));
                }
                return answer;
            }
            const std::string path(args.get("path") ? args.get("path")->as_string() : "");
            const Value* line = args.get("line");
            if (path.empty() || !line || !line->is_number() || line->as_double() < 1)
                return std::unexpected(std::string("design.locate takes a `node`, or a `path` and a `line` (from 1)"));
            if (!player.language_of(path)) return std::unexpected(std::format("no script or module `{}` (design.sources lists them)", path));
            const auto wanted = static_cast<std::uint32_t>(line->as_double());
            std::vector<NodeId> built = rt.built_on(generic_utf8(player.source_file(path)), wanted);
            if (built.empty()) built = rt.built_on(generic_utf8(player.source_file(path).lexically_normal()), wanted);
            Value::List nodes;
            for (const NodeId id : built) nodes.push_back(Value{}.set("node", rt.path(id)).set("built_at", std::string(rt.built_at(id))));
            return Value{}.set("path", path).set("line", static_cast<double>(wanted)).set("nodes", Value(std::move(nodes)));
        });
        add("design.edit", [this](const Value& args) -> VerbResult { return edit_text(args, {}); });
        add("design.set", [this](const Value& args) -> VerbResult {
            const Value* properties = args.get("props");
            if (!properties || !properties->map() || properties->map()->empty())
                return std::unexpected(std::string("design.set takes `node` and `props`: {name: value} (null takes one out)"));
            const std::string node(args.get("node") ? args.get("node")->as_string() : "");
            return step(structured(node, setting(*properties)), std::format("{}: {}", node, [&] {
                            std::string said;
                            for (const auto& [name, value] : *properties->map()) said += std::format("{}{} = {}", said.empty() ? "" : ", ", name, value.json());
                            return said;
                        }()));
        });
        add("design.insert", [this](const Value& args) -> VerbResult {
            const Value* code = args.get("code");
            if (!code || code->type() != Value::Type::text || code->as_string().empty())
                return std::unexpected(std::string("design.insert takes `parent` and `code`: an element as the language writes it"));
            std::optional<std::size_t> index;
            if (const Value* at = args.get("index"); at && at->is_number() && at->as_double() >= 0) index = static_cast<std::size_t>(at->as_double());
            const std::string parent(args.get("parent") ? args.get("parent")->as_string() : "");
            return step(structured(parent, inserting(std::string(code->as_string()), index)), std::format("insert into {}", parent));
        });
        add("design.remove", [this](const Value& args) -> VerbResult {
            const std::string node(args.get("node") ? args.get("node")->as_string() : "");
            return step(structured(node, removing()), std::format("remove {}", node));
        });
        add("design.steps", [this](const Value& args) -> VerbResult { return steps_made(args); });
        add("design.begin", [this](const Value& args) -> VerbResult {
            intent = std::string(args.get("intent") ? args.get("intent")->as_string() : "");
            if (intent.empty()) return std::unexpected(std::string("design.begin says what the session is for: `intent`"));
            // Kept before the first step: the state the session began from (nothing, when it is the last commit already).
            semantic::Tree tree(rt);
            const auto by = rt.current_invocation();
            auto start = history.commit(design_texts(), std::format("{} — begun", intent), by ? by->actor.text() : std::string("person"), agent::tree_hash(tree));
            if (by) rt.note({.actor = by->actor.text(), .text = intent});
            return Value{}.set("intent", intent).set("branch", history.head_branch()).set("commit", start ? Value(start->id) : Value{});
        });
        add("design.film", [this](const Value& args) -> VerbResult { return film(args); });
        add("design.show", [this](const Value& args) -> VerbResult { return show(args); });
        add("design.history.export", [this](const Value& args) -> VerbResult { return export_replay(args); });
        add("design.timeline", [this](const Value& args) -> VerbResult {
            std::size_t pictured = 0;
            if (args.get("pictures") && args.get("pictures")->as_bool()) pictured = picture_commits(12);
            if (const Value* at = args.get("at")) {
                if (auto seen = see_commit(std::string(at->as_string())); !seen) return std::unexpected(seen.error());
            } else if (const Value* by = args.get("step"); by && by->is_number()) {
                if (auto seen = step_in_time(static_cast<int>(by->as_double())); !seen) return std::unexpected(seen.error());
            }
            timeline_open = !args.get("show") || args.get("show")->as_bool();
            if (timeline_open) refresh_timeline();
            else rt.unmount("design-timeline");
            const Timeline model = timeline_model();
            Value::List lanes;
            for (const TimelineLane& lane : model.lanes) {
                Value::List commits;
                for (const TimelineCommit& commit : lane.commits)
                    commits.push_back(Value{}
                                          .set("id", commit.id)
                                          .set("message", commit.message)
                                          .set("actor", commit.actor)
                                          .set("column", static_cast<double>(commit.column))
                                          .set("picture", commit.picture ? Value(generic_utf8(*commit.picture)) : Value{})
                                          .set("shown", commit.shown));
                lanes.push_back(Value{}.set("branch", lane.branch).set("head", lane.head).set("commits", Value(std::move(commits))));
            }
            return Value{}
                .set("open", timeline_open)
                .set("shown", shown_now())
                .set("columns", static_cast<double>(model.columns))
                .set("lanes", Value(std::move(lanes)))
                .set("pictured", static_cast<double>(pictured));
        });
        // How fast the steps are seen (W14 step 4): every presentation's time, scaled.
        add("design.pace", [this](const Value& args) -> VerbResult {
            const Value *given = args.get("pace"), *show = args.get("show"), *newest = args.get("newest");
            const double before = pace;
            if (given) {
                if (!given->is_number() || !std::isfinite(given->as_double()) || given->as_double() < 0.25 || given->as_double() > 4)
                    return std::unexpected(std::string("pace is a number from 0.25 to 4 (1 as made; 2 twice as fast)"));
                pace = given->as_double();
                rt.set_design_presentation({Runtime::DesignPresentation::Kind::edit, pace});
            }
            if (show) {
                const std::string_view how = show->as_string();
                if (how != "steps" && how != "faster" && how != "result") return std::unexpected(std::string("show is steps, faster or result"));
                seeing = how;
            }
            if ((newest && newest->as_bool()) || seeing == "result") rt.show_newest();
            const Runtime::Waiting waiting = rt.unshown();
            return Value{}
                .set("pace", pace)
                .set("before", before)
                .set("show", followed() ? (seeing.empty() ? std::string("steps") : seeing) : std::string("result"))
                .set("unshown", static_cast<double>(waiting.places));
        });
        // Live Design's history (D-151): states of the design as commits on branches, under .omui/design/.
        held.add_to(add);
        // Previews and the variants board, in a stand-in (D-149 §2.12.3).
        add("design.preview", [this](const Value& args) -> VerbResult {
            auto texts = with_edits(args);
            if (!texts) return std::unexpected(texts.error());
            auto shown = stand_in(*texts);
            if (!shown) return std::unexpected(shown.error());
            // Split: what is there now beside it (the design's own texts, in a stand-in too).
            std::filesystem::path now;
            if (args.get("split") && args.get("split")->as_bool()) {
                auto current = stand_in(design_texts());
                if (!current) return std::unexpected(current.error());
                now = current->picture;
            }
            previewing = std::move(*texts);
            previewed = design_texts();
            show_preview(shown->picture, now);
            Value answer = Value{}.set("picture", generic_utf8(shown->picture)).set("changes", shown->changes);
            if (!now.empty()) answer.set("now", generic_utf8(now));
            return answer;
        });
        add("design.preview.accept", [this](const Value&) -> VerbResult { return accept_preview(); });
        add("design.preview.reject", [this](const Value&) -> VerbResult {
            if (!previewing) return std::unexpected(std::string("no preview is shown"));
            reject_preview();
            return Value{}.set("rejected", true);
        });
        add("design.variants", [this](const Value& args) -> VerbResult {
            const std::string brief(args.get("brief") ? args.get("brief")->as_string() : "");
            const Value* list = args.get("variants");
            if (brief.empty() || !list || !list->list() || list->list()->size() < 2 || list->list()->size() > 6)
                return std::unexpected(std::string("design.variants takes a `brief` and 2 to 6 `variants`: [{name, edits: [{path, text}]}]"));
            const auto by = rt.current_invocation();
            std::vector<Card> cards;
            std::map<std::string, std::string> branches;
            Value::List answered;
            for (const Value& variant : *list->list()) {
                const std::string name(variant.get("name") ? variant.get("name")->as_string() : "");
                if (!meng::agent::valid_ref_name(name) || name.contains('/')) return std::unexpected(std::format("`{}` cannot name a variant (letters, digits, - _ .)", name));
                auto texts = with_edits(variant);
                if (!texts) return std::unexpected(std::format("{}: {}", name, texts.error()));
                auto shown = stand_in(*texts);
                if (!shown) return std::unexpected(std::format("{}: {}", name, shown.error()));
                // Each variant is a branch of its own (D-151), its picture the commit's.
                const std::string branch = std::format("variant/{}", name);
                auto commit = history.commit_on(branch, *texts, std::format("{}: {}", brief, name), by ? by->actor.text() : std::string("person"), std::string());
                if (commit) (void)history.set_thumbnail(commit->id, shown->picture);
                branches[name] = branch;
                cards.push_back({name, shown->picture});
                answered.push_back(Value{}
                                       .set("name", name)
                                       .set("branch", branch)
                                       .set("commit", commit ? Value(commit->id) : Value{})
                                       .set("picture", generic_utf8(shown->picture))
                                       .set("changes", shown->changes));
            }
            variants = std::move(branches);
            show_board(cards, brief);
            return Value{}.set("brief", brief).set("variants", Value(std::move(answered)));
        });
        add("design.variants.pick", [this](const Value& args) -> VerbResult {
            return pick_variant(std::string(args.get("name") ? args.get("name")->as_string() : ""));
        });
        add("design.variants.close", [this](const Value&) -> VerbResult {
            if (variants.empty()) return std::unexpected(std::string("no variants are shown"));
            variants.clear();
            rt.unmount("design-variants");
            return Value{}.set("closed", true);
        });
        add("design.expect", [this](const Value& args) -> VerbResult {
            if (args.get("query") || args.get("motion")) {
                auto expected = expectation_of(args);
                if (!expected) return std::unexpected(expected.error());
                expected->by = participant();
                expectations.push_back(std::move(*expected));
            }
            Value::List list;
            for (const auto& x : expectations) list.push_back(expectation_value(x).set("by", x.by));
            return Value{}.set("expected", Value(std::move(list)));
        });
        add("design.check",
            [this](const Value&) -> VerbResult { return check_expectations(expectations); });
        add("design.handover",
            [this](const Value&) -> VerbResult {
                const auto journal = rt.action_journal();
                handed_over_at = journal.empty() ? 0 : journal.back().id;
                if (const auto by = rt.current_invocation())
                    rt.note({.actor = by->actor.text(), .text = "Your turn: try it, and tell me when you are done", .hands_back = true});
                return Value{}.set("from", static_cast<double>(handed_over_at));
            });
        add("design.save_scenario",
            [this](const Value& args) -> VerbResult {
                const std::string name(args.get("name") ? args.get("name")->as_string() : "");
                if (name.empty() || name.find_first_of("/\\.") != std::string::npos) return std::unexpected(std::string("`name`: a scenario's name, no path"));
                Value::List steps;
                for (const auto& entry : rt.action_journal())
                    if (entry.id > handed_over_at && entry.actor.starts_with("person:") && entry.exit_code == 0 && entry.action != "input")
                        steps.push_back(Value{}.set("node", entry.path).set("action", entry.action).set("args", entry.args));
                Value::List expect;
                for (const auto& x : expectations) expect.push_back(expectation_value(x));
                const Value scenario = Value{}.set("omui", "0.1").set("scenario", name).set("steps", Value(steps)).set("expect", Value(std::move(expect)));
                const auto file = player.manifest().base / "tests" / (name + ".scenario.xdef.json");
                std::error_code error;
                std::filesystem::create_directories(mcpplibs::os::fs::extended(file.parent_path()), error);
                std::ofstream(mcpplibs::os::fs::extended(file), std::ios::binary) << scenario.json() << '\n';
                return Value{}.set("file", generic_utf8(file)).set("steps", static_cast<double>(steps.size()));
            });
        add("design.replay",
            [this](const Value& args) -> VerbResult {
                const std::string name(args.get("name") ? args.get("name")->as_string() : "");
                const auto text = read_file(player.manifest().base / "tests" / (name + ".scenario.xdef.json"));
                if (!text) return std::unexpected(std::format("no scenario `{}` (tests/{}.scenario.xdef.json)", name, name));
                auto scenario = parse_json(*text);
                if (!scenario) return std::unexpected(std::format("{}: {}", name, scenario.error().text()));
                semantic::Tree tree(rt);
                Invocation as = rt.current_invocation().value_or(Invocation{});
                Value::List done;
                if (const Value* steps = scenario->get("steps"); steps && steps->list())
                    for (const Value& step : *steps->list()) {
                        as.args = step.get("args") ? *step.get("args") : Value{};
                        const Envelope e = tree.act(step.get("node") ? step.get("node")->as_string() : "", step.get("action") ? step.get("action")->as_string() : "", as);
                        FrameInput still;
                        still.time = rt.now();
                        (void)rt.frame(still);
                        done.push_back(Value{}.set("node", step.get("node") ? *step.get("node") : Value{}).set("exit", static_cast<double>(e.exit_code().value_or(1))));
                    }
                std::vector<Expectation> expected;
                if (const Value* list = scenario->get("expect"); list && list->list())
                    for (const Value& x : *list->list())
                        if (auto one = expectation_of(x)) expected.push_back(std::move(*one));
                return check_expectations(expected).set("steps", Value(std::move(done)));
            });
        add("design.discard", [this](const Value&) -> VerbResult {
            const Value dropped = player.discard_edits();
            if (const Value* list = dropped.get("discarded"); list && list->list())
                for (const Value& one : *list->list()) {
                    const std::string path(one.get("path")->as_string());
                    const std::string dropped_text(one.get("text")->as_string()), now = player.text(path).value_or(std::string());
                    known.changed(participant(), path, dropped_text, now, places_between(dropped_text, now), "discarded the edits", rt.now().count());
                }
            steps.clear();
            publish();
            return dropped;
        });
        add("design.commit", [this](const Value&) -> VerbResult {
            auto written = player.commit_edits();
            if (written) steps.clear();  // the files say what runs: the steps begin anew
            publish();
            return written;
        });
        add("design.changes", [this](const Value& args) -> VerbResult {
            const Value *limit = args.get("limit"), *actor = args.get("actor");
            const std::string who = actor && actor->type() == Value::Type::text && !actor->as_string().empty() ? meng::agent::participant_of(actor->as_string()) : std::string();
            std::vector<const DesignStep*> matching;
            for (const DesignStep& step : steps.all())
                if (who.empty() || step.who == who) matching.push_back(&step);
            const std::size_t most = limit && limit->is_number() && limit->as_double() >= 0 ? static_cast<std::size_t>(limit->as_double()) : 50;
            Value::List listed;
            for (std::size_t index = matching.size() - std::min(most, matching.size()); index < matching.size(); ++index) listed.push_back(step_value(*matching[index]));
            Value::List files;
            std::size_t added = 0, removed = 0;
            for (const Net& net : net_lines()) {
                files.push_back(Value{}.set("path", net.path).set("added", static_cast<std::int64_t>(net.counts.added)).set("removed", static_cast<std::int64_t>(net.counts.removed)));
                added += net.counts.added, removed += net.counts.removed;
            }
            const Runtime::Waiting waiting = rt.unshown();  // for the bar: places not shown yet, and since when
            Value unshown = Value{}.set("places", static_cast<double>(waiting.places));
            if (waiting.since) unshown.set("since_s", rt.now().count() - *waiting.since);
            return Value{}
                .set("unshown", std::move(unshown))
                .set("steps", Value(std::move(listed)))
                .set("total", static_cast<std::int64_t>(matching.size()))
                .set("files", Value(std::move(files)))
                .set("added", static_cast<std::int64_t>(added))
                .set("removed", static_cast<std::int64_t>(removed));
        });
        add("design.changes.window", [this](const Value& args) -> VerbResult {
            const Value* given = args.get("open");
            const bool open = !given || given->as_bool(true);
            const player::HostWindows& windows = player.windows();
            if (!windows.open || !windows.close)
                return std::unexpected(Failure{mlibs::error::Kind::refused, "this host shows one window: there is no window of changes to open", "design.changes answers the same steps"});
            windows.close("changes");  // made anew, also after the person closed it
            if (!open) return Value{}.set("open", false);
            View view = changes_window();
            const std::string& title = player.manifest().title.empty() ? player.manifest().id : player.manifest().title;
            auto made = windows.open("changes", changes_window_title(title));
            if (!made) return std::unexpected(Failure{mlibs::error::Kind::failed, std::format("the window of changes: {}", made.error()), "design.changes answers the same steps"});
            (*made)->mount("main", std::move(view));
            return Value{}.set("open", true);
        });
        add("design.changes.revert", [this](const Value& args) -> VerbResult {
            const Value* given = args.get("step");
            if (!given || !given->is_number()) return std::unexpected(std::string("design.changes.revert takes a `step` of design.changes, by its id"));
            return take_back(static_cast<std::uint64_t>(given->as_double()));
        });
    }
};

std::unique_ptr<player::Designer> make(Player& designed) { return std::make_unique<Design>(designed); }

// Linked into a program, it says so before the program's main: a player in development mode then has it.
[[maybe_unused]] const bool provided = (player::provide_designer(&make), true);

}  // namespace

}  // namespace mstudio::designer
