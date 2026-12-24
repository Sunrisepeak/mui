// mstudio.editors: what plays a document at an area (editors.cppm's `Playing`) — the preview's, the canvas's and a
// designer's alike: the moment goes on by the window's clock, a frame of the document at a time.
module mstudio.editors;

import std;
import mlibs.json;
import mlibs.quote;
import omui.ui.base;

namespace mstudio::editors {

namespace {
constexpr double well_into = 0.4;  // of its length
}

mlibs::json::Document read_state(std::string_view state) {
    auto parsed = mlibs::json::Document::parse(state.empty() ? std::string_view("{}") : state, "state");
    return parsed ? std::move(*parsed) : *mlibs::json::Document::parse("{}", "state");
}

std::string held_state(const Studio& studio, std::string_view area) {
    const auto& states = studio.states.peek();
    const auto found = states.find(std::string(area));
    return found == states.end() ? std::string() : found->second;
}

namespace {
// The moment a state holds. (Asked several times for each picture of each frame, and most states hold none.)
std::optional<double> held_time(std::string_view state) { return state.contains("\"time\"") ? read_state(state).root()["time"].number() : std::nullopt; }
}  // namespace
double time_in(std::string_view state) { return held_time(state).value_or(0); }

void keep_state(Studio& studio, std::string_view area_id, std::string_view member, std::string_view json) {
    for (const Area* each : areas_of(studio.workbench().layout()))
        if (each->id == area_id)
            return (void)studio.ask(std::format(R"({{"op":"workbench.area.state","area":{},"state":{}}})", mlibs::quote::json(area_id), state_with(each->state, member, json)));
    std::string& state = studio.on_canvas[std::string(area_id)];
    state = state_with(state, member, json);
    auto all = studio.states.peek();
    all.insert_or_assign(std::string(area_id), state);
    studio.states.set(std::move(all));
}

Playing::Playing(Studio& studio, const Area& area, std::string subject, bool on_canvas)
    : studio_(studio), area_(area), subject_(std::move(subject)), on_canvas_(on_canvas), length_([this] { return studio_.lasts(area_.of, studio_.reads(area_)); }) {}

Playing::~Playing() {
    if (timer_ && services_) services_->cancel(timer_);
}

double Playing::stated() const { return time_in(held_state(studio_, area_.id)); }

// Nobody has been to a moment of it: on a canvas what it is is seen better well into it than at its first frame, which
// is often still empty.
bool Playing::untouched() const { return on_canvas_ && !held_time(held_state(studio_, area_.id)); }
double Playing::stands() const { return untouched() ? length_.peek() * well_into : stated(); }

double Playing::moment() const { return on_ ? clock_.peek() : studio_.missed_moment(area_.id).value_or(stands()); }

double Playing::now() const {
    (void)studio_.states.get();
    (void)studio_.missed.get(), (void)studio_.missed_step.get();  // the film caught up on moves it
    return playing_.get() ? clock_.get() : studio_.missed_moment(area_.id).value_or(stands());
}

void Playing::tick() {
    timer_ = 0;
    if (!on_ || !services_) return;
    const double seconds = services_->now().count();
    if (const double at = stated(); at != stated_) stated_ = at, from_ = at, started_ = seconds;
    const double reached = ends_ > 0 ? std::fmod(from_ + seconds - started_, ends_) : from_ + seconds - started_;
    // One of its own frames, for as long as that frame is seen: nothing is drawn between two. (A thousandth of a frame
    // early is on time: a clock and a timer round, and a frame missed by that is shown twice, the next not at all.)
    const double frame = std::floor(reached * rate_ + 1e-3), at = rate_ > 0 ? frame / rate_ : reached;
    if (at != clock_.peek()) {
        clock_.set(at);
        studio_.running.set(Studio::Running{subject_, area_.of, at, weak_from_this()});
        if (node_) services_->invalidate_paint(node_);
    }
    // An ambient timer, as a caret's blink: the window wakes for it, a run waiting for the window to settle does not.
    const double next_in = rate_ > 0 ? std::max(0.001, (frame + 1) / rate_ - reached) : 1.0 / 60.0;
    timer_ = services_->ambient_after(omui::seconds(next_in), [weak = weak_from_this()] {
        if (const auto playing = weak.lock()) playing->tick();
    });
}

void Playing::start(double from) {
    if (!services_) return;
    const auto timed = mlibs::json::Document::parse(studio_.ask(std::format(R"({{"op":"time","subject":{},"at":{}}})", mlibs::quote::json(subject_), mlibs::quote::json(area_.of))).data, "time");
    const double length = timed ? timed->root()["duration"].number().value_or(0) : 0;
    ends_ = timed && timed->root()["ends"].boolean().value_or(false) ? length : 0;
    rate_ = timed ? timed->root()["rate"].number().value_or(0) : 0;
    from_ = from, started_ = services_->now().count(), on_ = true, stated_ = stated();
    clock_.set(from);
    playing_.set(true);
    if (!timer_) tick();
}

void Playing::stop() {
    if (!on_) return;
    on_ = false;
    if (timer_ && services_) services_->cancel(timer_);
    timer_ = 0;
    playing_.set(false);
    keep_state(studio_, area_.id, "time", std::format("{}", clock_.peek()));
    studio_.running.set(std::nullopt);
}

void Playing::toggle() { on_ ? stop() : start(stated()); }  // (one never looked at: from its start)

void Playing::seek(double time) {
    if (on_) return start(time);
    keep_state(studio_, area_.id, "time", std::format("{}", time));
}

namespace {
omui::Element narrow(omui::Element slider) { return std::move(slider.prop("min_width", omui::Source(omui::Value(48.0)))); }
}  // namespace

omui::Element Playing::strip(std::vector<omui::Element> more) {
    const std::string id = "preview." + id_of(area_.id) + ".run";
    const auto self = shared_from_this();
    std::vector<omui::Element> items{
        tool(id + ".first", "first", spoken("preview.first"), [self] { self->seek(0); }),
        omui::dynamic([id, self] {
            const bool on = self->playing_.get();
            std::vector<omui::Element> out;
            out.push_back(tool(id + ".play", on ? "pause" : "play", spoken(on ? "preview.pause" : "preview.play"), [self] { self->toggle(); }));
            return out;
        }),
        tool(id + ".last", "last", spoken("preview.last"), [self] { self->seek(self->length_.peek()); }),
        narrow(omui::slider({.id = id + ".moment",
                      .label = words("preview.moment", omui::Value{}.set("of", area_.of)),
                      .max = omui::derive([self] { return self->length_.get() > 0 ? self->length_.get() : 600.0; }),
                      .min = 0.0,
                      .step = 1.0 / 60.0,
                      .value = omui::derive([self] { return self->now(); }),
                      .on_changed = [self](double time) { self->seek(time); },
                      .grow = 1})),
        omui::box({.width = measures::gap}),
        // (Of a strip too narrow for all, how near it is seen leaves first, then the moment in figures.)
        leaving(quiet_text(id + ".time", omui::derive([self] {
                               return self->length_.get() > 0 ? std::format("{:05.2f} / {:05.2f} s", self->now(), self->length_.get()) : std::format("{:05.2f} s", self->now());
                           })), 2)};
    std::ranges::move(more, std::back_inserter(items));
    return omui::row({.id = id, .height = measures::head, .padding = omui::Edges(0, measures::gap), .gap = measures::gap / 2, .align = "center", .shrink = 0.0f, .background = "surface_variant", .overflow = "fold"}, std::move(items));
}

}  // namespace mstudio::editors
