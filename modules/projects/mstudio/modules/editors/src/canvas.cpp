// mstudio.editors: the canvas (editors.cppm, D-491) — the project on one infinite canvas (omui.ui.canvas): each document
// that has a picture lies there running, at its own size, under its name; one that has none and a designer of its own (a
// state machine, a rig, a part) as that designer shows it; the layout's cards beside them, each an editor in a frame. Where a document lies is laid out here, by its subject, until someone moves it: then it is a card of the
// layout, at its place. The camera, its wheel and its flights, what is on screen and what is live are the canvas's own.
module mstudio.editors;

import std;
import meng.agent;
import mlibs.json;
import mlibs.quote;
import mrender.vector;
import omui.ui.base;
import omui.ui.canvas;

namespace mstudio::editors {

namespace {

namespace world = omui::world;
using mlibs::quote::json;

constexpr double apart = 72;           // between two in a row, canvas units
constexpr double name_room = 0.34;     // between two rows, of the height of the upper: a name has room there seen from afar too
constexpr double groups_apart = 200;   // between what is of one subject and what is of the next
constexpr double least_row = 2400;     // a row goes on to here at least
constexpr float  name_tall = 22;       // over each, on screen, as tall however near it is seen
constexpr float  tools_high = 36;       // of what lies at its foot, more than what is left round all of it
constexpr std::array designed{720.0, 450.0};  // as large as what its designer shows lies there
constexpr float  least_named = 28;     // on screen: one narrower says no name
constexpr double rests_after = 0.25;   // seconds: the camera stands, and where it looks is kept

// What lies on the canvas: a document, or a card of the layout's.
struct Lying {
    std::string name, subject, of, editor, card;  // `card`: the layout's, where it has one
    bool document = false;
    world::WorldRect at;
};

struct Held;
// The canvases there are, by their scene's name: a behaviour is made by its canvas from its name alone.
std::map<std::string, std::weak_ptr<Held>, std::less<>>& canvases() {
    static std::map<std::string, std::weak_ptr<Held>, std::less<>> all;
    return all;
}

// What a canvas keeps while its area is open.
struct Held {
    Studio* studio = nullptr;
    std::string name;
    world::Scene* scene = nullptr;
    world::Labels labels;
    std::vector<omui::Rect> names;                               // where they were drawn last, in the canvas
    std::map<std::string, Lying, std::less<>> lying;             // by key
    std::map<std::string, std::array<double, 2>, std::less<>> places;  // where each document was laid first: it stays there
    omui::Signal<double> near = omui::signal(1.0);               // the camera's zoom, once it stands: pictures are as sharp
    omui::Signal<double> zoom = omui::signal(1.0);
    omui::Signal<bool> stands = omui::signal(true);              // the camera does
    omui::Signal<bool> empty = omui::signal(false);
    std::map<std::string, std::shared_ptr<Playing>, std::less<>> players;          // what plays each document that is live, by key
    omui::Signal<std::string> playable = omui::signal(std::string());  // the chosen document's key, where it has a length
    world::Host* host = nullptr;                                 // the canvas it is shown in, from its first frame
    std::array<double, 3> kept{0, 0, 1};                         // the layout's view as it was read last
    std::uint64_t moves = 0;
    omui::Watch follows, plays;

    Held() = default;
    Held(const Held&) = delete;
    Held& operator=(const Held&) = delete;
    ~Held() {
        follows = {}, plays = {};
        canvases().erase(name);
        if (scene) world::drop_scene(name);
    }

    void lay();
    void look();
    void choose();
    [[nodiscard]] std::string chosen() const;
    void moved(const world::Camera& camera);
    void put(std::string_view key);
};

// The documents of the project that have a picture and say how large it is, or a designer that shows them, by subject, in
// the outline's order.
std::vector<Lying> documents(Studio& studio) {
    std::vector<Lying> out;
    for (const std::string& subject : studio.designs()) {
        if (subject == "work") continue;  // records of what was done, not what is made
        const auto lay = [&](std::string name, std::string of, const std::optional<meng::agent::Design::Extent>& size) {
            if (!size || !(size->width > 0) || !(size->height > 0)) return false;
            out.push_back({.name = std::move(name), .subject = subject, .of = std::move(of), .editor = "preview", .card = {}, .document = true, .at = {0, 0, size->width, size->height}});
            return true;
        };
        const auto answer = studio.ask(std::format(R"({{"op":"tree","subject":{},"depth":1,"limit":400}})", json(subject)));
        const auto tree = mlibs::json::Document::parse(answer.data.empty() ? std::string_view("{}") : std::string_view(answer.data), "tree");
        // (A hidden file is the tools' own: a cut made to catch up.)
        const auto hidden = [](std::string_view of) { return of.starts_with('.') || of.contains("/."); };
        if (!answer.done || !tree || std::ranges::all_of(tree->root()["nodes"].items(), [&](const auto& node) { return hidden(node["address"].text().value_or("")); })) continue;
        // Its documents: what it says the size of. One that says none is a single picture, itself; else what of it draws.
        const auto each = [&](bool said) {
            bool some = false;
            for (const auto& node : tree->root()["nodes"].items()) {
                std::string of = node["address"].text().value_or("");
                if (of.empty() || hidden(of)) continue;
                // Named by the last of its address: the project's directories say nothing beside the picture.
                std::string_view name = of;
                name.remove_prefix(name.find_last_of("/#") + 1);
                if (name.ends_with(".ts")) name.remove_suffix(3);
                std::string called(name);
                // An interface in every state it is designed for, side by side, where it has some.
                auto size = said ? studio.said_extent(of, subject) : studio.extent(of, 0, subject);
                if (const auto states = size ? studio.said_extent(of + "@*", subject) : std::nullopt) size = states, of += "@*";
                if (lay(std::move(called), std::move(of), size)) some = true;
            }
            return some;
        };
        if (each(true)) continue;
        // None says how large it is, but a designer shows them: each it opens (of a file of several, each of those). (Before a
        // picture of them is tried, which may take a whole work played again.)
        const std::size_t before = out.size();
        const auto shown = [&](this const auto& shown, const mlibs::json::Document& nodes, bool inside) -> void {
            for (const auto& node : nodes.root()["nodes"].items()) {
                const std::string of(node["address"].text().value_or(""));
                if (of.empty() || hidden(of)) continue;
                const auto designer = studio.workbench().designer_of(subject, of);
                if (designer && designer->of == of && !designer->editor.empty()) {
                    out.push_back({.name = of.substr(of.find_last_of("/#") + 1), .subject = subject, .of = of, .editor = designer->editor, .card = {}, .document = true, .at = {0, 0, designed[0], designed[1]}});
                } else if (inside) {
                    const auto within = answered(studio, std::format(R"({{"op":"tree","subject":{},"at":{},"depth":1,"limit":400}})", json(subject), json(of)), "tree");
                    if (within) shown(*within, false);
                }
            }
        };
        shown(*tree, true);
        if (out.size() == before && !lay(subject, {}, studio.extent({}, 0, subject))) each(false);
    }
    // Several of one name (every module's `shot`) are told apart by their files.
    std::map<std::pair<std::string, std::string>, int> called;
    for (const Lying& one : out) ++called[{one.subject, one.name}];
    for (Lying& one : out) {
        const std::string_view file = std::string_view(one.of).substr(0, one.of.find('#'));
        if (called[{one.subject, one.name}] < 2 || file.empty() || file.size() == one.of.size()) continue;
        const std::string_view last = file.substr(file.find_last_of('/') + 1);
        one.name = std::format("{} · {}", last.substr(0, last.find('.')), one.name);
    }
    return out;
}

// The document's address, whatever of its states are shown.
std::string address_of(const Lying& one) { return one.of.substr(0, one.of.rfind('@')); }

std::string key_of(const Lying& one) { return !one.document ? id_of(one.card) : one.of.empty() ? id_of(one.subject) : id_of(std::format("{}.{}", one.subject, one.of)); }

// What lies there now: the project's documents and the layout's cards, each where it is.
void Held::lay() {
    const Layout& layout = studio->workbench().layout();
    std::map<std::string, Lying, std::less<>> now;
    std::vector<Lying> all = documents(*studio);
    double area = 0;
    for (const Lying& one : all) area += (one.at.width + apart) * (one.at.height + apart);
    const double row = std::max(least_row, 1.7 * std::sqrt(area));
    const auto under = [](double height) { return height + std::max(apart, name_room * height); };
    const auto beyond = [&](double height) { return std::max(under(height), height + groups_apart); };
    // Those laid before stay; what is new goes on after them, a subject at a time: beside the one before it where the
    // whole of it has room there, else in rows of its own.
    std::map<std::string, double, std::less<>> long_of;
    std::set<std::string, std::less<>> there;
    for (const Lying& one : all)
        if (there.insert(key_of(one)); !places.contains(key_of(one))) long_of[one.subject] += one.at.width + apart;
    double x = 0, y = 0, tall = 0;
    for (const auto& [key, place] : places)
        if (const auto was = lying.find(key); was != lying.end() && there.contains(key)) y = std::max(y, place[1] + beyond(was->second.at.height));
    std::string group;
    for (Lying& one : all) {
        const std::string key = key_of(one);
        auto place = places.find(key);
        if (place == places.end()) {
            if (!group.empty() && one.subject != group) {
                if (x + groups_apart - apart + long_of[one.subject] - apart <= row) x += groups_apart - apart;
                else x = 0, y += beyond(tall), tall = 0;
            }
            else if (x > 0 && x + one.at.width > row) x = 0, y += under(tall), tall = 0;
            group = one.subject;
            place = places.emplace(key, std::array{x, y}).first;
            x += one.at.width + apart, tall = std::max(tall, one.at.height);
        }
        one.at.x = place->second[0], one.at.y = place->second[1];
        now.emplace(key, std::move(one));
    }
    for (const Card& card : layout.canvas.cards) {
        // A document someone moved is where they put it; any other card is an editor's.
        {
            const auto of = std::ranges::find_if(now, [&](const auto& each) { return each.second.document && each.second.editor == card.editor && each.second.of == card.of && (card.subject.empty() || card.subject == each.second.subject); });
            if (of != now.end()) {
                of->second.card = card.id, of->second.at.x = card.x, of->second.at.y = card.y;
                continue;
            }
        }
        Lying one{.name = card.of.empty() ? card.editor : std::format("{} · {}", card.editor, card.of), .subject = card.subject, .of = card.of, .editor = card.editor, .card = card.id,
                  .document = false, .at = {card.x, card.y, card.w, card.h}};
        std::string key = key_of(one);
        now.insert_or_assign(std::move(key), std::move(one));
    }
    bool other = false;  // another set of them than before
    for (const auto& [key, one] : lying)
        if (!now.contains(key)) {
            other = true;
            if (const auto node = scene->find(key)) scene->remove(*node);
        }
    lying = std::move(now);
    for (const auto& [key, one] : lying) {
        const auto width = static_cast<float>(one.at.width), height = static_cast<float>(one.at.height);
        const auto node = scene->find(key);
        if (!node) {
            other = true;
            const world::NodeRef made = scene->add({.kind = one.document ? "document" : "card", .x = one.at.x, .y = one.at.y, .width = width, .height = height, .key = key, .fill = omui::Color::hex(0x8a8a94, 0.25f)});
            scene->set(made, "title", one.name);
            continue;
        }
        const world::WorldRect was = scene->rect(*node);
        if (was.x != one.at.x || was.y != one.at.y) scene->move(*node, one.at.x, one.at.y);
        if (static_cast<float>(was.width) != width || static_cast<float>(was.height) != height) scene->resize(*node, width, height);
    }
    empty.set(lying.empty());
    // Seen whole, it still is with what came or went: the camera goes there.
    if (other && host && !lying.empty() && kept == std::array{0.0, 0.0, 1.0}) host->animate_to(host->whole(scene->bounds()));
}

// The document what is chosen is in, by its key; empty where nothing on the canvas is.
std::string Held::chosen() const {
    const auto& all = studio->selection.peek();
    if (all.empty()) return {};
    const std::string subject = studio->designing.peek();
    for (const auto& [key, one] : lying) {
        const std::string document = address_of(one);
        const std::string_view first = all.front();
        if (one.document && one.subject == subject && first.starts_with(document) && (document.empty() || first.size() == document.size() || first[document.size()] == '/' || first[document.size()] == '#')) return key;
    }
    return {};
}

// What plays the chosen document is shown where it has a length.
void Held::choose() {
    std::string key = chosen();
    if (!key.empty()) {
        const Lying& one = lying.find(key)->second;
        const auto answer = studio->ask(std::format(R"({{"op":"time","subject":{},"at":{}}})", json(one.subject), json(address_of(one))));
        const auto timed = mlibs::json::Document::parse(answer.data.empty() ? std::string_view("{}") : std::string_view(answer.data), "time");
        if (!answer.done || !timed || !(timed->root()["duration"].number().value_or(0) > 0)) key.clear();
    }
    playable.set(std::move(key));
}

// The layout's view, where it is another than what was read of it last: the camera there.
void Held::look() {
    const Canvas& view = studio->workbench().layout().canvas;
    const std::array<double, 3> now{view.x, view.y, view.zoom};
    if (!host || now == kept) return;
    kept = now;
    const omui::Size shown = host->viewport();
    if (now == std::array{0.0, 0.0, 1.0}) return host->set_camera(host->whole(scene->bounds()));  // the whole of what is there
    host->set_camera({.x = view.x + shown.width / 2 / view.zoom, .y = view.y + shown.height / 2 / view.zoom, .zoom = view.zoom});
}

// The camera moved: once it stands, pictures are drawn for where it is, and the layout keeps the view a person chose (the
// whole of the scene, which is where a canvas opens, as no view: whatever is there then is seen whole).
void Held::moved(const world::Camera& camera) {
    zoom.set(camera.zoom);
    if (!host) return;
    if (moves > 0) stands.set(false);  // (first it is placed: that is no way there)
    (void)host->services().ambient_after(omui::seconds(rests_after), [weak = canvases()[name], mine = ++moves, camera] {
        const auto held = weak.lock();
        if (!held || held->moves != mine) return;
        held->stands.set(true);
        held->near.set(camera.zoom);
        // (Of a canvas shown before this one, or on its way still: not where it stands.)
        if (!held->host || !(held->host->camera() == camera)) return;
        const omui::Size shown = held->host->viewport();
        const world::Camera whole = held->host->whole(held->scene->bounds());
        const bool all = std::abs(whole.zoom - camera.zoom) < 1e-6 && std::abs(whole.x - camera.x) < 0.01 && std::abs(whole.y - camera.y) < 0.01;
        const std::array<double, 3> now = all ? std::array{0.0, 0.0, 1.0} : std::array{camera.x - shown.width / 2 / camera.zoom, camera.y - shown.height / 2 / camera.zoom, camera.zoom};
        if (std::ranges::equal(now, held->kept, [](double one, double other) { return std::abs(one - other) < 1e-4; })) return;
        held->kept = now;
        (void)held->studio->ask(std::format(R"({{"op":"workbench.canvas.view","x":{:.3f},"y":{:.3f},"zoom":{:.5f}}})", now[0], now[1], now[2]));
        const Canvas& view = held->studio->workbench().layout().canvas;
        held->kept = {view.x, view.y, view.zoom};
    });
}

// Let go where it was dragged to: one request. A document moved the first time becomes a card of the layout.
void Held::put(std::string_view key) {
    const auto node = scene->find(key);
    const auto found = lying.find(key);
    if (!node || found == lying.end()) return;
    const world::WorldRect at = scene->rect(*node);
    const Lying one = found->second;
    if (at.x == one.at.x && at.y == one.at.y) return;
    const auto reply = one.card.empty() ? studio->ask(std::format(R"({{"op":"workbench.canvas.place","editor":{},"of":{},"subject":{},"id":{},"x":{:.2f},"y":{:.2f},"w":{},"h":{}}})", json(one.editor), json(one.of),
                                                                  json(one.subject), json(std::string(key)), at.x, at.y, at.width, at.height))
                                        : studio->ask(std::format(R"({{"op":"workbench.canvas.move","card":{},"x":{:.2f},"y":{:.2f}}})", json(one.card), at.x, at.y));
    if (!reply.done) scene->move(*node, one.at.x, one.at.y), studio->say(reply.text);
}

// The names over what lies there, as tall on screen however near it is; pressed and dragged, one moves what it names.
class Names final : public world::Behavior {
public:
    explicit Names(std::weak_ptr<Held> held) : held_(std::move(held)) {}
    std::string_view name() const override { return "names"; }
    int priority() const override { return 100; }

    world::Claim pointer(world::Host& host, const world::PointerInput& input) override {
        const auto held = held_.lock();
        if (!held) return world::Claim::pass;
        if (input.kind == omui::PointerKind::down) {
            if (input.button != omui::MouseButton::left) return world::Claim::pass;
            const auto named = at(host, input.screen);
            if (!named) return world::Claim::pass;
            dragged_ = std::string(host.scene().key(*named));
            from_ = input.world, was_ = host.scene().rect(*named);
            if (input.clicks == 2) {  // twice: the whole of it
                host.animate_to(host.whole(was_, 48));
                dragged_.clear();
            }
            return world::Claim::take;
        }
        const auto node = dragged_.empty() ? std::nullopt : host.scene().find(dragged_);
        if (!node) return world::Claim::take;
        if (input.kind == omui::PointerKind::cancel) host.scene().move(*node, was_.x, was_.y), dragged_.clear();
        else host.scene().move(*node, was_.x + input.world[0] - from_[0], was_.y + input.world[1] - from_[1]);
        if (input.kind == omui::PointerKind::up) {
            // Let go where it was pressed: what it names is chosen.
            const world::WorldRect now = host.scene().rect(*node);
            const std::string key = std::exchange(dragged_, {});
            const auto one = held->lying.find(key);
            if (now.x != was_.x || now.y != was_.y) held->put(key);
            else if (one != held->lying.end() && one->second.document && !one->second.of.empty())
                (void)held->studio->ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json(one->second.subject), json(address_of(one->second))));
        }
        return world::Claim::take;
    }

    // The bare ground pressed: nothing is chosen.
    bool tap(world::Host& host, const world::PointerInput& input) override {
        const auto held = held_.lock();
        if (!held || held->studio->selection.peek().empty() || host.scene().hit(input.world[0], input.world[1])) return false;
        (void)held->studio->ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", json(held->studio->designing.peek())));
        return true;
    }

    // (Escape is the window's: `window.put_away`.) 1: all there is; 2: the document what is chosen is in; space: that one played, or stopped.
    bool key(world::Host& host, const omui::KeyEvent& pressed) override {
        const auto held = held_.lock();
        if (!held || pressed.mods.has(omui::Modifier::ctrl) || pressed.mods.has(omui::Modifier::meta) || pressed.mods.has(omui::Modifier::alt)) return false;
        const auto see = [&](const world::WorldRect& of, float margin) { host.animate_to(host.whole(of, margin)); };
        if (pressed.key == omui::Key::digit1 && host.scene().size() > 0) return see(host.scene().bounds(), 24), true;
        if (pressed.key == omui::Key::space) {
            const auto plays = held->players.find(held->playable.peek());
            return plays != held->players.end() && plays->second ? (plays->second->toggle(), true) : false;
        }
        if (pressed.key != omui::Key::digit2) return false;
        if (const auto node = host.scene().find(held->chosen())) see(host.scene().rect(*node), 48);
        return true;
    }

    void paint_under(world::Host& host, mrender::DisplayList&) override {
        const auto held = held_.lock();
        if (!held || held->host == &host) return;
        // Shown anew: from where the layout says it looks, once this frame is drawn; its keys work at once.
        held->host = &host, held->kept = {0, 0, 1};
        (void)host.services().ambient_after(omui::seconds(0), [weak = held_] {
            const auto held = weak.lock();
            if (!held) return;
            held->look();
            if (held->host) held->studio->keys_to(held->host->node());
        });
    }
    void paint_over(world::Host& host, mrender::DisplayList& list) override {
        const auto held = held_.lock();
        if (!held) return;
        omui::Services& services = host.services();
        const omui::Theme& theme = services.theme();
        const world::Camera camera = host.camera();
        held->names.clear();
        for (const world::NodeRef node : seen(host)) {
            const omui::Rect screen = camera.to_screen(host.scene().rect(node), host.viewport());
            if (screen.width < least_named) continue;
            const std::string key(host.scene().key(node));
            const world::DrawContext context{.scene = host.scene(), .node = node, .list = list, .screen = screen, .zoom = camera.zoom, .tier = 0, .theme = theme, .fonts = &services.fonts()};
            const bool moves = key == dragged_;
            const auto& label = held->labels.get(context, moves ? key + "!" : key, std::string(host.scene().text(node, "title")), 12, 500, theme.color(moves ? "accent" : "text_muted"), "caption");
            const omui::Rect band = band_of(host, node, screen);
            held->names.push_back({band.x, band.y, std::min(band.width, label.size().width + 8), band.height});
            list.push_clip(band);
            if (band.y == screen.y) list.fill_rect({band.x, band.y, held->names.back().width, band.height}, mrender::Paint::solid(theme.color("surface")));
            world::Labels::paint(label, list, {band.x + (band.y == screen.y ? 4 : 1), band.y + 3});
            list.pop_clip();
        }
    }
    void unmounted(world::Host&) override {
        if (const auto held = held_.lock()) held->host = nullptr;
    }

private:
    // On screen, with the names of those that begin just under it.
    static std::vector<world::NodeRef> seen(world::Host& host) {
        const world::Camera camera = host.camera();
        world::WorldRect shown = camera.visible(host.viewport());
        shown.height += name_tall / camera.zoom;
        std::vector<world::NodeRef> out;
        host.scene().query(shown, out);
        return out;
    }
    // Where one's name is: over it; where something else lies there (all of it seen from afar), along its own top edge.
    static omui::Rect band_of(world::Host& host, world::NodeRef node, const omui::Rect& screen) {
        const omui::Rect over{screen.x, screen.y - name_tall, screen.width, name_tall};
        const world::Camera camera = host.camera();
        const auto low = camera.to_world({over.x + 1, over.y + 1}, host.viewport()), high = camera.to_world({over.x + std::min(over.width, 80.0f), over.bottom() - 1}, host.viewport());
        std::vector<world::NodeRef> there;
        host.scene().query({low[0], low[1], high[0] - low[0], high[1] - low[1]}, there);
        const bool taken = std::ranges::any_of(there, [&](world::NodeRef each) { return host.scene().key(each) != host.scene().key(node); });
        return taken ? omui::Rect{screen.x, screen.y, screen.width, name_tall} : over;
    }
    static std::optional<world::NodeRef> at(world::Host& host, omui::Point pressed) {
        const std::vector<world::NodeRef> all = seen(host);
        for (const world::NodeRef node : all | std::views::reverse) {
            const omui::Rect screen = host.camera().to_screen(host.scene().rect(node), host.viewport());
            if (screen.width >= least_named && band_of(host, node, screen).contains(pressed)) return node;
        }
        return std::nullopt;
    }

    std::weak_ptr<Held> held_;
    std::string dragged_;
    std::array<double, 2> from_{};
    world::WorldRect was_;
};

// A card of the layout's: its editor in a frame, at the card's size; what makes it an area of the window at its corner.
omui::Element panel(Studio& studio, const Lying& one) {
    const std::string id = id_of(one.card);
    const Area as_area{.id = one.card, .editor = one.editor, .of = one.of, .state = {}, .subject = one.subject};
    // A canvas on a card would hold the canvas again, without end: said instead.
    omui::Element body = one.editor == "canvas" ? omui::text({.id = "card." + id + ".self", .text = words("canvas.self"), .style = "caption", .color = "text_muted"}) : view_of(one.editor)(studio, as_area);
    return omui::column({.id = "card." + id, .min_width = 0, .grow = 1, .background = "background", .border_color = "border", .border_width = 1, .radius = 6, .clip = true,
                         .label = words("canvas.card", omui::Value{}.set("card", one.card))},
                        {omui::row({.padding = omui::Edges(0, 4), .align = "center", .shrink = 0.0f, .background = "surface_variant"},
                                   {omui::spacer(), omui::button({.id = "card." + id + ".expand", .text = words("canvas.expand"), .variant = omui::ButtonVariant::ghost, .on_activated = [&studio, card = one.card] {
                                                                      (void)studio.ask(std::format(R"({{"op":"workbench.canvas.expand","card":{}}})", json(card)));
                                                                  }})}),
                         omui::column({.min_height = 0, .grow = 1}, {std::move(body)})});
}

// A document as its designer shows it: seen here, and worked on inside (pressed twice, or Enter); pressed once, it is chosen.
omui::Element designed_view(Studio& studio, const Area& area) {
    const auto choose = [&studio, area] { (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[{}]}})", json(area.subject), json(area.of))); };
    // (Inside, nothing of it is chosen yet: the whole of it is what one is in.)
    const auto enter = [&studio, area] {
        if (studio.ask(std::format(R"({{"op":"workbench.designer.enter","subject":{},"of":{}}})", json(area.subject), json(area.of))).done) (void)studio.ask(std::format(R"({{"op":"select","subject":{},"at":[]}})", json(area.subject)));
    };
    studio.workbench().shows_editor(area.editor);
    omui::Element shown = omui::column({.min_width = 0, .min_height = 0, .grow = 1}, {view_of(area.editor)(studio, area)});
    shown.prop("pointer_events", omui::Source(omui::Value(std::string("none"))));
    omui::Element out = omui::column({.id = id_of(area.id) + ".designed", .min_width = 0, .min_height = 0, .grow = 1, .background = "background", .border_color = "border", .border_width = 1, .clip = true,
                                      .label = area.of,
                                      .on = {{"pointer_down",
                                              [choose, enter](const omui::Value& args) {
                                                  const auto event = omui::event_from_value(args);
                                                  const auto* pressed = event ? std::get_if<omui::PointerEvent>(&*event) : nullptr;
                                                  if (pressed && pressed->button == omui::MouseButton::left) pressed->clicks >= 2 ? enter() : choose();
                                              }}}},
                                     {std::move(shown)});
    // What is said and done at it is marked at the whole of it.
    out.shows = [subject = area.subject, of = area.of](const omui::Showing& asked) -> std::optional<omui::Rect> {
        const std::string_view at = asked.target.at;
        if (asked.target.subject != subject || asked.place || !at.starts_with(of) || (at.size() > of.size() && at[of.size()] != '/')) return std::nullopt;
        return asked.services.drawn_bounds(asked.node);
    };
    out.places = [subject = area.subject, of = area.of](const omui::NodeIn& at) { return std::vector<omui::DomainPlace>{{subject, of, at.services.drawn_bounds(at.node)}}; };
    return out;
}

std::shared_ptr<Held> held_for(Studio& studio, const Area& area) {
    auto held = studio.kept<Held>(area);
    if (held->studio) return held;
    held->studio = &studio;
    held->name = std::format("mstudio.canvas.{:x}.{}", reinterpret_cast<std::uintptr_t>(&studio), area.id);
    canvases()[held->name] = held;
    held->scene = &world::scene(held->name);
    Held* const own = held.get();
    const auto of = [own](const world::Scene& scene, world::NodeRef node) -> const Lying* {
        const auto found = own->lying.find(scene.key(node));
        return found == own->lying.end() ? nullptr : &found->second;
    };
    using enum world::Tier::Draw;
    held->scene->kind("document", {.tiers = {{0, box}, {12, promote}},
                                   .draw = {},
                                   .promote = [own, of](const world::Scene& scene, world::NodeRef node) {
                                       const Lying* const one = of(scene, node);
                                       if (!one) return omui::box({});
                                       if (one->editor != "preview") return designed_view(*own->studio, {.id = "canvas." + std::string(scene.key(node)), .editor = one->editor, .of = one->of, .state = {}, .subject = one->subject});
                                       return document(*own->studio, {.id = "canvas." + std::string(scene.key(node)), .editor = "preview", .of = one->of, .state = {}, .subject = one->subject}, own->near, own->stands,
                                                       own->players[std::string(scene.key(node))]);
                                   },
                                   .role = omui::Role::group});
    held->scene->kind("card", {.tiers = {{0, box}, {12, promote}},
                               .draw = {},
                               .promote = [own, of](const world::Scene& scene, world::NodeRef node) {
                                   const Lying* const one = of(scene, node);
                                   return one ? panel(*own->studio, *one) : omui::box({});
                               },
                               .role = omui::Role::group});
    held->follows = omui::Watch([own] {
        (void)own->studio->layout.get();
        (void)own->studio->domains.get();
        omui::untracked([&] { own->lay(), own->look(); });
    });
    held->plays = omui::Watch([own] {
        (void)own->studio->selection.get();
        (void)own->studio->designing.get();
        (void)own->studio->domains.get();
        omui::untracked([&] { own->choose(); });
    });
    return held;
}

// A project with nothing to see: what will be here, and the two ways to begin — a first source, an agent.
omui::Element nothing_yet(Studio& studio, const std::string& id) {
    const Studio::Beginning& beginning = studio.beginning;
    std::vector<omui::Element> said{omui::text({.id = id + ".none", .text = words("canvas.none"), .style = "body", .color = "text"})};
    if (beginning.write)
        said.push_back(omui::button({.id = id + ".begin", .text = words("canvas.begin"), .variant = omui::ButtonVariant::primary, .on_activated = [&studio] {
            if (const auto written = studio.beginning.write(); !written) studio.say(written.error());
            studio.refresh();
        }}));
    if (const std::string missing = beginning.missing ? beginning.missing() : std::string(); !missing.empty()) {
        said.push_back(omui::text({.id = id + ".unread", .text = words("canvas.unread"), .style = "body", .color = "text"}));
        said.push_back(omui::text({.id = id + ".missing", .text = missing, .style = "code", .color = "text"}));
    }
    if (!beginning.command.empty()) {
        said.push_back(omui::text({.id = id + ".reach", .text = words("canvas.reach"), .style = "caption", .color = "text_muted"}));
        said.push_back(omui::text({.id = id + ".command", .text = beginning.command, .style = "code", .color = "text"}));
    }
    omui::Element whole = omui::column({.id = id + ".nothing", .gap = 12, .justify = "center", .align = "center"}, std::move(said));
    whole.prop("position", omui::Source(omui::Value(std::string("absolute"))));
    for (const char* side : {"left", "top", "right", "bottom"}) whole.prop(side, omui::Source(omui::Value(0.0)));
    return whole;
}

}  // namespace

omui::Element canvas(Studio& studio, const Area& area) {
    static std::once_flag once;
    std::call_once(once, [] {
        world::register_behavior("mstudio.names", [](std::string_view name) -> std::unique_ptr<world::Behavior> {
            const auto found = canvases().find(name);
            return std::make_unique<Names>(found == canvases().end() ? std::weak_ptr<Held>() : found->second);
        });
    });
    const std::shared_ptr<Held> held = held_for(studio, area);
    const std::string id = "canvas." + id_of(area.id);
    const Canvas& view = studio.workbench().layout().canvas;
    const bool chosen = view.x != 0 || view.y != 0 || view.zoom != 1;  // else the whole of what is there
    omui::Element ground = omui::canvas({.id = id + ".ground",
                                         .background = omui::Prop<omui::Fill>("surface_variant"),
                                         .behaviors = std::vector<std::string>{"mstudio.names:" + held->name},
                                         .covered_bottom = tools_high,
                                         .label = words("canvas.label"),
                                         .live_input = "shared",
                                         .promotion = "always",
                                         .scene = held->name,
                                         .start = chosen ? "" : "fit",
                                         .on_camera_changed = [weak = std::weak_ptr(held)](double x, double y, double zoom) {
                                             if (const auto held = weak.lock()) held->moved({.x = x, .y = y, .zoom = zoom});
                                         }});
    // (What lies on it is as large as it is: not what the canvas is made as large as.)
    ground.prop("grow", omui::Source(omui::Value(1.0))).prop("min_width", omui::Source(omui::Value(0.0))).prop("min_height", omui::Source(omui::Value(0.0)));
    ground.written = [weak = std::weak_ptr(held)](const omui::NodeIn& at) {
        std::vector<omui::Rect> out;
        const auto held = weak.lock();
        if (!held) return out;
        const omui::Rect whole = at.services.bounds(at.node);
        for (const omui::Rect& name : held->names) out.push_back({whole.x + name.x, whole.y + name.y, name.width, name.height});
        return out;
    };
    const auto nearer = [weak = std::weak_ptr(held)](double factor) {
        const auto held = weak.lock();
        if (!held || !held->host) return;
        world::Camera next = held->host->camera();
        next.zoom_at({held->host->viewport().width / 2, held->host->viewport().height / 2}, factor, held->host->viewport(), 0.01, 16);
        held->host->animate_to(next);
    };
    omui::Element tools = omui::row({.id = id + ".tools", .padding = omui::Edges(2), .gap = 2, .align = "center", .background = "surface", .border_color = "border", .border_width = 1, .radius = 8},
                                    {tool(id + ".farther", "minus", spoken("canvas.farther"), [nearer] { nearer(0.8); }),
                                     // How near; pressed, the whole of what is there.
                                     omui::button({.id = id + ".zoom", .text = omui::derive([zoom = held->zoom] { return std::format("{}%", static_cast<int>(std::lround(zoom.get() * 100))); }),
                                                   .variant = omui::ButtonVariant::ghost,
                                                   .on_activated = [weak = std::weak_ptr(held)] {
                                                       if (const auto held = weak.lock(); held && held->host && held->scene->size() > 0)
                                                           held->host->animate_to(held->host->whole(held->scene->bounds()));
                                                   }}),
                                     tool(id + ".nearer", "plus", spoken("canvas.nearer"), [nearer] { nearer(1.25); })});
    tools.prop("position", omui::Source(omui::Value(std::string("absolute")))).prop("right", omui::Source(omui::Value(12.0))).prop("bottom", omui::Source(omui::Value(12.0)));
    omui::Element nearness = omui::when([empty = held->empty] { return !empty.get(); }, [tools = std::move(tools)] { return tools; });
    return omui::box({.id = id, .min_width = 0, .min_height = 0, .grow = 1, .clip = true, .label = words("canvas.label")},
                     {std::move(ground), std::move(nearness),
                      over_ground(studio, id,
                                  [held] {
                                      const auto plays = held->players.find(held->playable.get());
                                      return plays == held->players.end() ? std::shared_ptr<Playing>() : plays->second;
                                  }),
                      omui::when([empty = held->empty] { return empty.get(); }, [&studio, id] { return nothing_yet(studio, id); })});
}

}  // namespace mstudio::editors
