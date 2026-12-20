// mstudio.editors: the window's model, the person's session (editors.cppm).
module mstudio.editors;

import std;
import mlibs.hash;
import meng.agent;
import meng.agent.control;
import mlibs.json;
import mrender.raster;
import openas;

namespace mstudio::editors {

struct Studio::Impl {
    Workbench* workbench = nullptr;
    std::vector<meng::agent::Subject*> domains;
    openas::Actor person;
    std::unique_ptr<meng::agent::SubjectSession> session;
    // The pictures read, by what they show and their scale: each with the domain's state and the moment it was drawn at.
    struct Drawn {
        std::uint64_t state = 0;
        double time = 0, scale = 0;
        std::shared_ptr<const mrender::raster::Surface> surface;
    };
    std::map<std::string, Drawn, std::less<>> pictures;
    // Each area's image in the window's store, and the picture it holds now.
    struct Shown {
        mrender::ImageStore* store = nullptr;
        mrender::ImageRef image;
        const mrender::raster::Surface* from = nullptr;
    };
    std::map<std::string, Shown, std::less<>> images;
    // The state the history compares with.
    std::optional<Snapshot> marked;
    // The domains that draw their moments in vectors, by subject.
    std::map<std::string, Drawer, std::less<>> drawers;
    // Each other participant's colour: the order it came in (kept as others come and go).
    std::map<std::string, std::size_t, std::less<>> hues;
    [[nodiscard]] std::size_t hue_of(std::string_view actor) {
        const auto found = hues.find(actor);
        if (found != hues.end()) return found->second;
        const std::size_t next = hues.size() + 1;  // 0 is the theme's `agent`, the first agent's in omui's presence
        hues.emplace(std::string(actor), next);
        return next;
    }

    [[nodiscard]] meng::agent::Subject* designed() const {
        for (meng::agent::Subject* subject : domains)
            if (subject->design()) return subject;
        return nullptr;
    }
    // Whether an operation changes something (its catalog's effect is not a reading); a design's own requests read.
    [[nodiscard]] bool changes(std::string_view operation) const {
        std::vector<meng::agent::Subject*> subjects{workbench};
        std::ranges::copy(domains, std::back_inserter(subjects));
        for (meng::agent::Subject* subject : subjects)
            for (const auto& entry : subject->operations())
                if (entry.operation.name == operation) return entry.operation.effect != openas::Effect::read;
        return false;
    }
};

Studio::Studio(Workbench& workbench, std::vector<meng::agent::Subject*> domains, openas::Actor person) : impl_(std::make_unique<Impl>()) {
    impl_->workbench = &workbench;
    impl_->domains = std::move(domains);
    impl_->person = std::move(person);
    std::vector<meng::agent::Subject*> subjects{&workbench};
    std::ranges::copy(impl_->domains, std::back_inserter(subjects));
    impl_->session = std::make_unique<meng::agent::SubjectSession>(std::move(subjects), meng::agent::SessionOptions{.actor = impl_->person});
    // What changes the workbench elsewhere (an agent's request on another session) shows here too.
    workbench.on_change([this](std::string_view operation) { refresh(operation); });
    refresh();
}
Studio::~Studio() = default;

Workbench& Studio::workbench() noexcept { return *impl_->workbench; }
meng::agent::SubjectSession& Studio::session() noexcept { return *impl_->session; }
std::string Studio::person() const { return openas::format(impl_->person); }

std::vector<meng::agent::Subject*> Studio::subjects() const {
    std::vector<meng::agent::Subject*> out{impl_->workbench};
    std::ranges::copy(impl_->domains, std::back_inserter(out));
    return out;
}

std::string Studio::domain() const {
    const meng::agent::Subject* subject = impl_->designed();
    return subject ? std::string(subject->name()) : std::string();
}

std::expected<Snapshot, std::string> Studio::snapshot() {
    meng::agent::Subject* subject = impl_->designed();
    meng::agent::Design* design = subject ? subject->design() : nullptr;
    if (!design || !design->facets().structure) return std::unexpected(std::string("no domain here has a structure"));
    const bool properties = design->facets().properties;
    // Depth first from the top; a tree larger than this is read no further (a state is compared as far as it goes).
    constexpr std::size_t most = 100000;
    Snapshot out;
    std::vector<std::string> pending{""};
    while (!pending.empty() && out.nodes.size() < most) {
        const std::string at = std::move(pending.back());
        pending.pop_back();
        auto children = design->children(at);
        if (!children) {
            if (at.empty()) return std::unexpected(children.error());
            continue;
        }
        for (meng::agent::DesignNode& node : *children) {
            Snapshot::Node one{.kind = std::move(node.kind), .values = {}};
            if (properties)
                if (auto values = design->properties(node.address))
                    for (meng::agent::DesignProperty& property : *values) one.values.emplace(std::move(property.name), std::move(property.value));
            if (node.children > 0) pending.push_back(node.address);
            out.nodes.insert_or_assign(std::move(node.address), std::move(one));
        }
    }
    return out;
}

void Studio::draws(std::string_view subject, Drawer drawer) { impl_->drawers.insert_or_assign(std::string(subject), std::move(drawer)); }

std::expected<Drawing, std::string> Studio::drawing(std::string_view of, double time) {
    const meng::agent::Subject* subject = impl_->designed();
    if (!subject) return std::unexpected(std::string("no domain here is designed"));
    const auto drawer = impl_->drawers.find(subject->name());
    if (drawer == impl_->drawers.end()) return std::unexpected(std::format("`{}` gives no vectors: its picture is read", subject->name()));
    return drawer->second(of, time);
}

void Studio::mark() {
    if (auto now = snapshot()) impl_->marked = std::move(*now);
}

std::vector<Difference> Studio::since_mark() {
    auto now = snapshot();
    if (!now) return {};
    if (!impl_->marked) {
        impl_->marked = std::move(*now);
        return {};
    }
    return differences(*impl_->marked, *now);
}

std::vector<Difference> differences(const Snapshot& before, const Snapshot& after) {
    std::vector<Difference> out;
    auto old = before.nodes.begin();
    auto now = after.nodes.begin();
    // Both maps in address order: one pass, as a merge.
    while (old != before.nodes.end() || now != after.nodes.end()) {
        if (now == after.nodes.end() || (old != before.nodes.end() && old->first < now->first)) {
            out.push_back({.address = old->first, .kind = Difference::Kind::removed, .property = {}, .before = old->second.kind, .after = {}});
            ++old;
            continue;
        }
        if (old == before.nodes.end() || now->first < old->first) {
            out.push_back({.address = now->first, .kind = Difference::Kind::added, .property = {}, .before = {}, .after = now->second.kind});
            ++now;
            continue;
        }
        if (old->second.kind != now->second.kind)
            out.push_back({.address = now->first, .kind = Difference::Kind::retyped, .property = {}, .before = old->second.kind, .after = now->second.kind});
        std::set<std::string> names;
        for (const auto& [name, value] : old->second.values) names.insert(name);
        for (const auto& [name, value] : now->second.values) names.insert(name);
        for (const std::string& name : names) {
            const auto was = old->second.values.find(name);
            const auto is = now->second.values.find(name);
            const std::string from = was == old->second.values.end() ? "null" : was->second, to = is == now->second.values.end() ? "null" : is->second;
            if (from != to) out.push_back({.address = now->first, .kind = Difference::Kind::changed, .property = name, .before = from, .after = to});
        }
        ++old;
        ++now;
    }
    return out;
}

void Studio::share(const Governance& governance) {
    impl_->session = std::make_unique<meng::agent::SubjectSession>(subjects(), meng::agent::SessionOptions{.access = governance.access,
                                                                                                         .actor = impl_->person,
                                                                                                         .facts = governance.facts,
                                                                                                         .changes = governance.changes,
                                                                                                         .claims = governance.claims,
                                                                                                         .clock = governance.clock,
                                                                                                         .approvals = governance.approvals,
                                                                                                         .levels = governance.levels});
    refresh();
}

std::map<std::string, std::string> Studio::sources() {
    meng::agent::Subject* subject = impl_->designed();
    meng::agent::Sources* kept = subject ? subject->design()->sources() : nullptr;
    return kept ? kept->texts() : std::map<std::string, std::string>{};
}

void Studio::refresh(std::string_view operation) {
    // The domains' states are read from their sources (a domain's files): not for a change of the workbench alone.
    const bool domains_too = !operation.starts_with("workbench.");
    // Equal values tell no one: a reading that finds nothing changed costs the views nothing.
    omui::batch([&] {
        // The layout without its areas' states, and the states apart: a moment moved draws again what shows it alone.
        const Layout& now = impl_->workbench->layout();
        Layout bare = now;
        std::map<std::string, std::string> held;
        for (const Area* each : areas_of(now)) {
            held.emplace(each->id, each->state);
            if (Area* mine = find_area(bare, each->id)) mine->state.clear();
        }
        layout.set(write_layout(bare));
        states.set(std::move(held));
        selection.set(impl_->workbench->selection(person()));
        const meng::agent::Subject* subject = impl_->designed();
        if (domains_too) {
            state.set(subject ? subject->state_hash() : 0);
            std::string all;
            for (const meng::agent::Subject* each : impl_->domains) all += std::format("{:016x}", each->state_hash());
            domains.set(mlibs::hash::fnv1a(all));
        }
        const Governance& rule = impl_->workbench->governance();
        std::string said;
        if (rule.levels) said = std::format("agents: {}", meng::agent::control::level_name(rule.levels->level));
        if (rule.approvals)
            if (const std::size_t waiting = rule.approvals->list({}, true).size(); waiting > 0) said += std::format(" · {} waiting for you", waiting);
        policy.set(said);
        // Who else is where: the others' selections, then the claims held (each with what for).
        const std::string me = openas::short_form(impl_->person);
        const auto short_of = [](const std::string& actor) { return openas::parse(actor) ? openas::short_form(*openas::parse(actor)) : actor; };
        std::vector<omui::PresenceMark> marks;
        for (const auto& [participant, addresses] : impl_->workbench->selections()) {
            const std::string who = short_of(participant);
            if (who == me) continue;
            for (const std::string& address : addresses)
                marks.push_back({.actor = who, .address = address, .property = {}, .intent = {}, .holds = false, .subtree = false, .hue = impl_->hue_of(who)});
        }
        // A claim names its part under its subject ("poster/ground/house"); the designed domain's are its addresses.
        const std::string within = subject ? std::format("{}/", subject->name()) : std::string();
        if (rule.claims)
            for (const meng::agent::Claim& claim : rule.claims->held(rule.clock ? rule.clock() : 0)) {
                const std::string who = short_of(claim.actor);
                if (who == me) continue;
                const std::string address = !within.empty() && claim.part.starts_with(within) ? claim.part.substr(within.size()) : claim.part;
                marks.push_back({.actor = who, .address = address, .property = claim.property, .intent = claim.intent, .holds = true,
                                 .subtree = claim.subtree, .hue = impl_->hue_of(who)});
            }
        presence.set(std::move(marks));
    });
}

std::vector<omui::PresenceMark> Studio::presence_at(std::string_view address) const {
    std::vector<omui::PresenceMark> out;
    for (const omui::PresenceMark& mark : presence.peek()) {
        // A claim of a part and everything inside it marks what is inside too.
        if (mark.address == address || (mark.subtree && address.starts_with(mark.address + "/"))) out.push_back(mark);
    }
    return out;
}

std::vector<omui::PresenceMark> Studio::presence_in(std::string_view of) const {
    std::vector<omui::PresenceMark> out;
    for (const omui::PresenceMark& mark : presence.peek())
        if (of.empty() || mark.address == of || mark.address.starts_with(std::string(of) + "/")) out.push_back(mark);
    return out;
}

Studio::Reply Studio::ask(std::string_view request) {
    Reply out;
    impl_->session->request(request, [&](std::string_view record) {
        auto parsed = mlibs::json::Document::parse(record, "record");
        if (!parsed) return;
        const auto root = parsed->root();
        const std::string kind = root["kind"].text().value_or("");
        if (kind == "data" && out.data.empty()) out.data = root["data"].dump();
        if (kind == "error") {
            out.code = root["code"].text().value_or("");
            out.text = root["text"].text().value_or("");
        }
        if (kind == "result") out.done = root["exitCode"].integer().value_or(-1) == 0;
    });
    if (out.done && impl_->changes(meng::agent::operation_of(request))) refresh(meng::agent::operation_of(request));
    return out;
}

std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> Studio::picture(std::string_view of, double time, double scale,
                                                                                         std::string_view named) {
    meng::agent::Subject* subject = impl_->designed();
    if (!named.empty()) {
        subject = nullptr;
        for (meng::agent::Subject* each : impl_->domains)
            if (each->name() == named && each->design()) subject = each;
    }
    if (!subject) return std::unexpected(named.empty() ? std::string("no domain here is designed: nothing has a picture") : std::format("no designed subject `{}` here", named));
    const std::uint64_t now = subject->state_hash();
    // One kept for each subject, document and scale (an editor reads it at its size and at the size it is shown at).
    const std::string key = std::format("{}/{}@{}", subject->name(), of, scale);
    auto kept = impl_->pictures.find(key);
    if (kept != impl_->pictures.end() && kept->second.state == now && kept->second.time == time) return kept->second.surface;
    auto drawn = subject->design()->preview({.at = std::string(of), .time = time, .format = std::string(meng::agent::rgba8), .scale = scale});
    if (!drawn) return std::unexpected(std::move(drawn.error()));
    if (drawn->format != meng::agent::rgba8 || drawn->bytes.size() != std::size_t{drawn->width} * drawn->height * 4)
        return std::unexpected(std::format("`{}` drew no {}×{} RGBA8 picture of `{}`", subject->name(), drawn->width, drawn->height, of));
    auto surface = std::make_shared<mrender::raster::Surface>(static_cast<int>(drawn->width), static_cast<int>(drawn->height));
    std::memcpy(surface->pixels().data(), drawn->bytes.data(), drawn->bytes.size());
    impl_->pictures.insert_or_assign(key, Impl::Drawn{.state = now, .time = time, .scale = scale, .surface = surface});
    return surface;
}

mrender::ImageRef Studio::image(std::string_view area, mrender::ImageStore& store, const std::shared_ptr<const mrender::raster::Surface>& picture) {
    auto [place, made] = impl_->images.try_emplace(std::string(area));
    Impl::Shown& shown = place->second;
    if (!made && shown.store == &store && shown.from == picture.get()) return shown.image;
    if (!made && shown.store == &store && store.update(shown.image, picture)) {
        shown.from = picture.get();
        return shown.image;
    }
    // A first picture, or one of another size: an image of its own (the one before let go).
    if (!made && shown.store == &store) store.remove(shown.image);
    shown = {.store = &store, .image = store.add(picture), .from = picture.get()};
    return shown.image;
}

std::string id_of(std::string_view address) {
    // An element id is 1–128 of [A-Za-z0-9_.-] (openmui S-8): '/' becomes '.', anything else outside them '_'.
    std::string out(address);
    for (char& at : out)
        if (at == '/') at = '.';
        else if (!std::isalnum(static_cast<unsigned char>(at)) && at != '_' && at != '.' && at != '-') at = '_';
    return out;
}

}  // namespace mstudio::editors
