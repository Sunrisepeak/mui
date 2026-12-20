// mstudio.editors: the window's model, the person's session (editors.cppm).
module mstudio.editors;

import std;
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
    workbench.on_change([this](std::string_view) { refresh(); });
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

void Studio::refresh() {
    // Equal values tell no one: a reading that finds nothing changed costs the views nothing.
    omui::batch([&] {
        layout.set(write_layout(impl_->workbench->layout()));
        selection.set(impl_->workbench->selection(person()));
        const meng::agent::Subject* subject = impl_->designed();
        state.set(subject ? subject->state_hash() : 0);
        const Governance& rule = impl_->workbench->governance();
        std::string said;
        if (rule.levels) said = std::format("agents: {}", meng::agent::control::level_name(rule.levels->level));
        if (rule.approvals)
            if (const std::size_t waiting = rule.approvals->list({}, true).size(); waiting > 0) said += std::format(" · {} waiting for you", waiting);
        policy.set(said);
    });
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
    if (out.done && impl_->changes(meng::agent::operation_of(request))) refresh();
    return out;
}

std::expected<std::shared_ptr<const mrender::raster::Surface>, std::string> Studio::picture(std::string_view of, double time, double scale) {
    meng::agent::Subject* subject = impl_->designed();
    if (!subject) return std::unexpected(std::string("no domain here is designed: nothing has a picture"));
    const std::uint64_t now = subject->state_hash();
    // One kept for each document and scale (an editor reads it at its size and at the size it is shown at).
    const std::string key = std::format("{}@{}", of, scale);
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
