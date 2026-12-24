module omui.host.headless;

import std;
import omui.core;
import omui.view;
import omui.semantic;
import omui.agent;
import mrender.raster;
import mrender.vector;
import mrender.frame;
import mlibs.text;
import mlibs.text.harfbuzz;
import mlibs.image;
import mlibs.compose;
import mlibs.trace;
import mrender.text;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::warn;
}

namespace omui {

namespace {

Stages stages_of(HeadlessLevel level) {
    switch (level) {
        case HeadlessLevel::semantics: return Stages::semantics;
        case HeadlessLevel::layout: return Stages::layout;
        case HeadlessLevel::pixels:
        case HeadlessLevel::session: return Stages::paint;
    }
    return Stages::paint;
}

}  // namespace

struct Headless::Impl {
    HeadlessOptions                             options;
    std::vector<mlibs::image::Image>                 recording;  // record()'s frames, premultiplied
    std::optional<Rect>                         recording_region;
    std::unique_ptr<mlibs::text::FontCollection>    own_fonts;
    std::unique_ptr<Runtime>                    runtime;
    std::unique_ptr<semantic::Tree>             tree;
    std::unique_ptr<mrender::text::GlyphCache>        glyphs;
    // The frame's entry (mrender.frame): the host hands its layers over and composes nothing itself.
    mrender::CpuFrame                            window;  // the window's: one layer, the interface's
    mrender::CpuFrame                            camera;  // framed()'s: the scene under the camera, then what stays fixed
    mrender::raster::Surface                             close;   // … and its picture
    mrender::FrameSubject                        picture;  // the window's frame, for agents: beside `ui` at the endpoint
    mrender::raster::Surface                             surface;
    std::uint64_t                               rendered = 0;   // the list hash the surface shows
    std::uint64_t                               shown_list = 0; // the list hash of the last frame shown (frame_shown)
    bool                                        have_pixels = false;
    mrender::DamageTracker                       damage;         // what the next list changes
    agent::Served                                endpoint;  // through the agent surface's slot (agent::endpoint_slot)
    bool                                        requests_held = false;  // the application is not ready yet
    std::int64_t                                frame = -1;
    Point                                       pointer_at{};          // where move() last put it
    bool                                        pointer_held = false;  // the interface keeps it (a pointer lock)

    void render_now() {
        const mrender::DisplayList& list = runtime->display_list();
        const std::uint64_t h = mrender::frame_key(list, runtime->images());  // an image changed in place draws anew
        if (have_pixels && h == rendered) return;
        const int w = static_cast<int>(std::lround(options.size.width * options.scale));
        const int hgt = static_cast<int>(std::lround(options.size.height * options.scale));
        if (surface.width() != w || surface.height() != hgt) surface = mrender::raster::Surface(w, hgt);
        if (!have_pixels) damage.invalidate();
        mlibs::trace::Span span("render", "host");
        const mrender::Resources resources{&runtime->images(), glyphs.get()};
        // Only the rows the new list can change: the same bytes as a full render.
        const auto rows = damage.update(list, w, hgt, options.scale, resources);
        if (!rows.empty()) {
            const mrender::FrameLayer ui_layer{.name = "ui", .list = &list, .resources = resources, .scale = options.scale, .object_ids = true};
            mrender::FrameOptions how;
            how.background = options.background;
            how.rows = rows;
            if (options.parallel_raster) how.parallel = &raster_parallel();
            how.external = [this](std::uint64_t number) { return runtime->picture(number); };
            (void)window.render({&ui_layer, 1}, surface, how);
        }
        rendered = h;
        have_pixels = true;
    }

    // What a capture takes: the frame, or — while a design's changes are being shown place by place — the application as
    // it is now, whole, drawn apart (never half shown; Runtime::complete_list).
    mrender::raster::Surface whole;
    mrender::CpuFrame        apart;
    const mrender::raster::Surface& captured() {
        const mrender::DisplayList& list = runtime->complete_list();
        if (&list == &runtime->display_list()) {
            render_now();
            return surface;
        }
        const int w = static_cast<int>(std::lround(options.size.width * options.scale));
        const int hgt = static_cast<int>(std::lround(options.size.height * options.scale));
        if (whole.width() != w || whole.height() != hgt) whole = mrender::raster::Surface(w, hgt);
        const mrender::FrameLayer ui_layer{.name = "ui", .list = &list, .resources = {&runtime->images(), glyphs.get()}, .scale = options.scale};
        mrender::FrameOptions how;
        how.background = options.background;
        how.external = [this](std::uint64_t number) { return runtime->picture(number); };
        (void)apart.render({&ui_layer, 1}, whole, how);
        return whole;
    }
};

// Defined below, used where a session opens.
namespace {
std::expected<mlibs::image::View, ViewFailure> view_of(const mrender::raster::Surface& s, float scale, std::optional<Rect> region);
}
std::expected<std::vector<std::uint8_t>, ViewFailure> encoded(std::expected<std::vector<std::uint8_t>, std::string> bytes);

std::unique_ptr<mlibs::text::FontCollection> headless_fonts() {
    // The host brings its text measure (terminal design §9): HarfBuzz, unless the program installed a shaper.
    if (!mlibs::compose::process().get(mlibs::text::shaper_slot))
        if (auto installed = mlibs::text::harfbuzz::install(); !installed) warn("the text shaper: {}", installed.error().message);
    auto fonts = std::make_unique<mlibs::text::FontCollection>();
    if (auto loaded = fonts->add_defaults(); !loaded) warn("the default fonts did not load: {}", loaded.error());
    return fonts;
}

Headless::Headless(HeadlessOptions options) : impl_(std::make_unique<Impl>()) {
    Impl& d = *impl_;
    d.options = std::move(options);
    install_drawing();  // what its renderer draws, where the program installed none
    register_primitives();  // the primitives by name, for the documents and agents a headless program serves
    mlibs::text::FontCollection* fonts = d.options.fonts;
    if (!fonts) {
        d.own_fonts = headless_fonts();
        fonts = d.own_fonts.get();
    }
    RuntimeOptions ro;
    ro.theme = d.options.theme;
    ro.fonts = fonts;
    ro.clock = hanim::Clock::virtual_time();
    ro.size = d.options.size;
    ro.scale = d.options.scale;
    ro.reduce_motion = d.options.reduce_motion;
    ro.stages = stages_of(d.options.level);
    ro.complete_frames = d.options.complete_frames;
    d.runtime = std::make_unique<Runtime>(std::move(ro));
    d.runtime->set_renderer("cpu");
    d.runtime->set_device_tier(d.options.tier, std::format("headless, drawn as on {}", mlibs::pipeline::name(d.options.tier)));
    d.tree = std::make_unique<semantic::Tree>(*d.runtime);
    d.glyphs = std::make_unique<mrender::text::GlyphCache>(*fonts);
    // A file offered is taken (the runtime keeps it: offered_files); the
    // drawing in vectors is the agent's capture.
    d.runtime->set_pointer_lock([this](bool held) { return impl_->pointer_held = held, true; });
    d.runtime->set_file_offer([](const Runtime::OfferedFile&) { return true; });
    d.runtime->set_svg_capture([this](Rect region) -> std::expected<std::string, ViewFailure> {
        auto capture = svg(region);
        if (!capture) return std::unexpected(capture.error());
        return std::move(capture->svg);
    });
    if (d.options.level >= HeadlessLevel::pixels) {
        d.runtime->set_png_capture(capture());
        // The window's frame is among the process's subjects (D-162): its layers, its pixels, what drew one —
        // drawn when read, as this host draws only when asked.
        d.picture.show(d.window, d.surface, [this] { impl_->render_now(); });
        d.runtime->add_subject(d.picture);
    }
    // A session's endpoint is the agent surface's (agent::endpoint_slot): a program built without it serves
    // none, as where local endpoints are not supported. What it captures goes through the surface's table, so
    // such a program does not carry the encoders either (png() and svg() are theirs who call them).
    const agent::EndpointService* surface = mlibs::compose::process().get(agent::endpoint_slot);
    const agent::CaptureService* captures = agent::captures();  // its pictures: absent, a capture says so
    // Asked for and not there: said, with the way to it (D-186) — a test that makes its own host is its program's root.
    if (!surface && d.options.level == HeadlessLevel::session)
        warn("a session was asked for, but this program has not installed the agent surface: no endpoint is served "
             "(`omui::run` installs it in the `app` and `full` worlds; a program that makes its own host calls `omui::agent::install()` first)");
    if (surface && d.options.level == HeadlessLevel::session) {
        agent::EndpointOptions eo;
        eo.name = d.options.endpoint_name.empty() ? d.options.app : d.options.endpoint_name;
        eo.directory = d.options.endpoint_directory;
        eo.protocol.app = d.options.app;
        eo.protocol.capture = [this, captures](Rect region) -> std::expected<std::vector<std::uint8_t>, ViewFailure> {
            Impl& held = *impl_;
            if (held.options.level < HeadlessLevel::pixels) return std::unexpected(ViewFailure{ViewError::below_level});
            if (!captures) return std::unexpected(ViewFailure{ViewError::no_pixel_capture});
            auto view = view_of(held.captured(), held.options.scale, region);
            if (!view) return std::unexpected(view.error());
            return encoded(captures->png(*view));
        };
        eo.protocol.capture_svg = [this, captures](Rect region) -> std::expected<agent::VectorCapture, ViewFailure> {
            Impl& held = *impl_;
            if (!captures) return std::unexpected(ViewFailure{ViewError::no_vector_capture});
            const mrender::Resources resources{&held.runtime->images(), held.glyphs.get()};
            return captures->vector_capture(*held.runtime, resources, region, held.options.scale, held.options.background);
        };
        eo.protocol.pixel_owner = [this](Point at) { return node_at_pixel(at); };
        eo.protocol.input = d.options.agent_input;
        d.endpoint = agent::Served(*surface, *d.runtime, std::move(eo));
        if (auto r = d.endpoint.start(); !r) {
            warn("the agent endpoint did not start: {}", r.error());
            d.endpoint.reset();
        }
    }
}

Headless::~Headless() {
    if (impl_->endpoint) impl_->endpoint.stop();
    // What reads the runtime, then the runtime, while the host is whole (the desktop's and the Web's order): its
    // components go with it, and one letting go of the pointer as it goes (a world's viewport) calls the host's
    // pointer lock — into a host half taken down, that wrote through a pointer libc++ has already cleared.
    impl_->endpoint.reset();
    impl_->tree.reset();
    impl_->runtime.reset();
}

Runtime& Headless::runtime() noexcept { return *impl_->runtime; }
semantic::Tree& Headless::tree() noexcept { return *impl_->tree; }
const HeadlessOptions& Headless::options() const noexcept { return impl_->options; }
agent::Endpoint* Headless::endpoint() noexcept { return impl_->endpoint.get(); }
void Headless::hold_requests(bool held) noexcept { impl_->requests_held = held; }

NodeId Headless::mount(std::string_view slot, View view) { return impl_->runtime->mount(slot, std::move(view)); }

seconds Headless::now() const noexcept { return impl_->options.fps.time_of(std::max<std::int64_t>(0, impl_->frame)); }
std::int64_t Headless::frame_index() const noexcept { return impl_->frame; }

FrameOutput Headless::step(std::vector<InputEvent> events, std::optional<seconds> at) {
    Impl& d = *impl_;
    std::optional<agent::AgentInput> given;
    const auto agent_begin = events.size();
    if (d.endpoint && !d.requests_held) {
        d.endpoint.pump();
        // An agent's input (--agent-input), a frame's worth, after the host's own.
        given = d.endpoint.take_input();
        if (given) events.insert(events.end(), std::make_move_iterator(given->events.begin()), std::make_move_iterator(given->events.end()));
    }
    ++d.frame;
    FrameInput in;
    in.time = at ? *at : d.options.fps.time_of(d.frame);
    in.events = std::move(events);
    std::array<InputAttribution, 1> attribution;
    if (given && in.events.size() > agent_begin) {
        attribution[0] = {agent_begin, in.events.size(), given->actor, given->session, given->from};
        in.attribution = attribution;
    }
    FrameOutput out = d.runtime->frame(in);
    // Moved to a display of another scale (a ResizeEvent's scale, as a window's host gives it): its pixels follow,
    // drawn again at the new scale. The window's size stays the host's, so a test resizing the layout within it keeps
    // one canvas; a recording over a scale change holds frames of two sizes, which an animation file cannot.
    if (d.runtime->scale() != d.options.scale) {
        d.options.scale = d.runtime->scale();
        d.have_pixels = false;
    }
    // A frame with something new to show is shown (as a window's host shows
    // it), at its virtual time; its cost is not measured (it would make the
    // pixels differ from run to run).
    if (out.repainted)
        if (const std::uint64_t h = d.runtime->display_list().hash(); h != d.shown_list) {
            d.shown_list = h;
            d.runtime->frame_shown({*in.time});
        }
    return out;
}

bool Headless::wait(const std::function<bool()>& done, std::chrono::milliseconds limit) {
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (!done()) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        (void)impl_->runtime->queue().drain();  // what the other thread asks of this one; no frame, so nothing moves
        std::this_thread::sleep_for(std::chrono::microseconds(250));
    }
    return true;
}

FrameOutput Headless::advance(seconds duration) {
    const seconds end = now() + duration;
    FrameOutput out = step();
    while (now() < end) out = step();
    return out;
}

std::size_t Headless::settle(seconds limit) {
    const seconds end = now() + limit;
    std::size_t frames = 0;
    while (true) {
        FrameOutput out = step();
        ++frames;
        const bool timer_soon = out.next_work && *out.next_work <= end;  // a caret's blink is no work to wait for
        if ((!out.animating && !timer_soon) || now() >= end) break;
    }
    return frames;
}

void Headless::move(Point p) {
    PointerEvent e;
    e.kind = PointerKind::move;
    e.position = p;
    e.movement = {p.x - impl_->pointer_at.x, p.y - impl_->pointer_at.y};
    impl_->pointer_at = p;
    step({e});
}
void Headless::move_by(Point movement) {
    PointerEvent e;
    e.kind = PointerKind::move;
    e.position = impl_->pointer_at;
    e.movement = movement;
    step({e});
}
bool Headless::pointer_held() const noexcept { return impl_->pointer_held; }

void Headless::click(Point p, MouseButton button) {
    PointerEvent down;
    down.kind = PointerKind::down;
    down.position = p;
    down.button = button;
    down.buttons = 1;
    PointerEvent up = down;
    up.kind = PointerKind::up;
    up.buttons = 0;
    PointerEvent move = down;
    move.kind = PointerKind::move;
    move.button = MouseButton::none;
    move.buttons = 0;
    step({move, down, up});
}

NodeId Headless::find(std::string_view id) const {
    const Runtime& runtime = *impl_->runtime;
    if (const NodeId whole = runtime.find(id); runtime.valid(whole)) return whole;
    const std::string end = std::format("/{}", id);
    std::vector<NodeId> left{runtime.root()};
    while (!left.empty()) {
        const NodeId at = left.back();
        left.pop_back();
        if (runtime.path(at).ends_with(end)) return at;
        const auto held = runtime.children(at);
        std::ranges::copy(held | std::views::reverse, std::back_inserter(left));
    }
    return {};
}

namespace {

// What a node draws itself, by its id: the node's, and after a `/` its own. None: no node draws it.
struct Item {
    NodeId holder;
    spec::SemanticNode drawn;
};
std::optional<Item> item_of(const Headless& window, const Runtime& runtime, std::string_view id) {
    for (auto cut = id.rfind('/'); cut != std::string_view::npos && cut > 0; cut = id.rfind('/', cut - 1)) {
        const NodeId holder = window.find(id.substr(0, cut));
        if (!runtime.valid(holder)) continue;
        if (auto drawn = runtime.virtual_item(holder, id.substr(cut + 1))) return Item{holder, std::move(*drawn)};
    }
    return std::nullopt;
}

// The person at a window, as its books name them.
Actor person_at(const Runtime& runtime) {
    const std::string_view named = runtime.window_person();
    const auto cut = named.find(':');
    return {"person", cut == std::string_view::npos ? std::string("user") : std::string(named.substr(cut + 1)), {}};
}

}  // namespace

Rect Headless::bounds(std::string_view id) const {
    const Runtime& runtime = *impl_->runtime;
    if (const NodeId node = find(id); runtime.valid(node)) return runtime.drawn_bounds(node);
    const auto item = item_of(*this, runtime, id);
    if (!item || !item->drawn.bounds || item->drawn.states.has(State::offscreen)) return {};
    return {item->drawn.bounds->x, item->drawn.bounds->y, item->drawn.bounds->width, item->drawn.bounds->height};
}

std::string Headless::text(std::string_view id, std::string_view property) const {
    const Runtime& runtime = *impl_->runtime;
    const NodeId node = find(id);
    if (!runtime.valid(node)) return {};
    const Value value = runtime.get(node, property);
    return value.type() == Value::Type::text ? std::string(value.as_string()) : value.json();
}

bool Headless::click(std::string_view id) {
    Runtime& runtime = *impl_->runtime;
    NodeId node = find(id);
    if (impl_->options.level == HeadlessLevel::semantics) {
        // No layout, no points: a click is the node's activation, as a person's would be.
        if (!runtime.valid(node)) return false;
        Invocation call;
        call.actor = person_at(runtime);
        (void)runtime.act(node, "activate", call);
        step();
        return true;
    }
    const Rect box = bounds(id);
    if (box.empty() || !Rect{0, 0, impl_->options.size.width, impl_->options.size.height}.contains(box.center())) return false;
    if (!runtime.valid(node)) node = item_of(*this, runtime, id)->holder;
    // A hand presses what it sees there: the node, what it holds or what holds it — nothing laid over it.
    const auto within = [&](NodeId inner, NodeId outer) {
        while (runtime.valid(inner) && inner != outer) inner = runtime.parent(inner);
        return runtime.valid(inner);
    };
    const NodeId seen = runtime.hit_test(box.center());
    if (!within(seen, node) && !within(node, seen)) return false;
    click(box.center());
    return true;
}

std::string Headless::act(std::string_view id, std::string_view action, Value args) {
    const Runtime& runtime = *impl_->runtime;
    const NodeId node = find(id);
    const auto item = runtime.valid(node) ? std::nullopt : item_of(*this, runtime, id);
    if (!runtime.valid(node) && !item) return std::format("nothing in the window is `{}`", id);
    Invocation call;
    call.actor = person_at(runtime);
    call.args = std::move(args);
    const Envelope answer = impl_->tree->act(item ? item->drawn.id : runtime.path(node), action, call);
    settle();
    return answer.exit_code() == std::optional<int>(0) ? std::string() : answer.ndjson();
}

void Headless::key(Key k, Modifiers mods) {
    KeyEvent down;
    down.key = k;
    down.mods = mods;
    KeyEvent up = down;
    up.kind = KeyKind::up;
    step({down, up});
}

void Headless::type(std::string_view text) { step({TextEvent{std::string(text)}}); }

void Headless::scroll(Point at, Point delta, bool precise) {
    WheelEvent w;
    w.position = at;
    w.delta = delta;
    w.precise = precise;
    step({w});
}

void Headless::focus_next(bool backward) { key(Key::tab, backward ? Modifiers(Modifier::shift) : Modifiers{}); }

const mrender::raster::Surface& Headless::pixels() {
    impl_->render_now();
    return impl_->surface;
}

namespace {

// The pixels of a region (logical coordinates), as an image view of the surface.
std::expected<mlibs::image::View, ViewFailure> view_of(const mrender::raster::Surface& s, float scale, std::optional<Rect> region) {
    int x0 = 0, y0 = 0, x1 = s.width(), y1 = s.height();
    if (region) {
        const PixelRect r = mlibs::geom::snap(*region, scale);
        x0 = std::clamp(r.x, 0, s.width());
        y0 = std::clamp(r.y, 0, s.height());
        x1 = std::clamp(r.x + r.width, x0, s.width());
        y1 = std::clamp(r.y + r.height, y0, s.height());
    }
    if (x1 <= x0 || y1 <= y0) return std::unexpected(ViewFailure{ViewError::empty_region});
    return mlibs::image::View{reinterpret_cast<const std::uint8_t*>(s.row(y0) + x0), x1 - x0, y1 - y0, s.width() * 4,
                         mlibs::image::Alpha::premultiplied};
}

}  // namespace

// A picture's bytes, or why it could not be encoded.
std::expected<std::vector<std::uint8_t>, ViewFailure> encoded(std::expected<std::vector<std::uint8_t>, std::string> bytes) {
    if (!bytes) return std::unexpected(ViewFailure{ViewError::capture_failed, std::move(bytes.error())});
    return std::move(*bytes);
}

std::expected<std::vector<std::uint8_t>, ViewFailure> Headless::png(std::optional<Rect> region) {
    Impl& d = *impl_;
    if (d.options.level < HeadlessLevel::pixels) return std::unexpected(ViewFailure{ViewError::below_level});
    auto v = view_of(d.captured(), d.options.scale, region);
    if (!v) return std::unexpected(v.error());
    return encoded(mlibs::image::encode_png(*v));
}

std::expected<const mrender::raster::Surface*, ViewFailure> Headless::framed(Rect frame, std::string_view fixed) {
    Impl& d = *impl_;
    if (d.options.level < HeadlessLevel::pixels) return std::unexpected(ViewFailure{ViewError::below_level});
    if (frame.width <= 0 || frame.height <= 0) return std::unexpected(ViewFailure{ViewError::empty_region, "a camera on an empty region"});
    // The list in two: the fixed slot's drawing (a top-level node: its commands carry their own
    // transform, window coordinates) and everything else, which the camera frames.
    const NodeId kept = fixed.empty() ? NodeId{} : d.runtime->find(fixed);
    mrender::DisplayList scene, over;
    int inside = 0;
    for (const mrender::Command& command : d.runtime->display_list().commands()) {
        const auto* begin = std::get_if<mrender::BeginNode>(&command);
        if (inside == 0 && begin && d.runtime->valid(kept) && d.runtime->node_at_index(begin->node) == kept) inside = 1;
        else if (inside > 0 && begin) ++inside;
        else if (inside > 0 && std::holds_alternative<mrender::EndNode>(command)) {
            over.append_command(command);
            --inside;
            continue;
        }
        (inside > 0 ? over : scene).append_command(command);
    }
    const Size window = d.options.size;
    // The region scaled to fit the window, centred, then to device pixels.
    const float fit = std::min(window.width / frame.width, window.height / frame.height);
    const float left = (window.width - frame.width * fit) / 2 - frame.x * fit, top = (window.height - frame.height * fit) / 2 - frame.y * fit;
    const int width = static_cast<int>(std::lround(window.width * d.options.scale)), height = static_cast<int>(std::lround(window.height * d.options.scale));
    if (d.close.width() != width || d.close.height() != height) d.close = mrender::raster::Surface(width, height);
    const mrender::Resources resources{&d.runtime->images(), d.glyphs.get()};
    // Two layers: the scene through the camera, then the fixed slot as it is.
    const std::array layers{
        mrender::FrameLayer{.name = "scene",
                            .list = &scene,
                            .resources = resources,
                            .scale = d.options.scale * fit,
                            .transform = mrender::Affine::scale(d.options.scale, d.options.scale) * mrender::Affine::translate(left, top) * mrender::Affine::scale(fit, fit),
                            .effect_scale = d.options.scale},
        mrender::FrameLayer{.name = "fixed", .list = &over, .resources = resources, .scale = d.options.scale}};
    mrender::FrameOptions how;
    how.background = d.options.background;
    how.external = [&d](std::uint64_t number) { return d.runtime->picture(number); };
    (void)d.camera.render(std::span(layers).first(over.commands().empty() ? 1 : 2), d.close, how);
    return &d.close;
}

std::expected<std::vector<std::uint8_t>, ViewFailure> Headless::framed_png(Rect frame, std::string_view fixed) {
    auto picture = framed(frame, fixed);
    if (!picture) return std::unexpected(std::move(picture.error()));
    auto v = view_of(**picture, impl_->options.scale, std::nullopt);
    if (!v) return std::unexpected(v.error());
    return encoded(mlibs::image::encode_png(*v));
}

std::expected<void, ViewFailure> Headless::save_png(const std::filesystem::path& file, std::optional<Rect> region) {
    Impl& d = *impl_;
    if (d.options.level < HeadlessLevel::pixels) return std::unexpected(ViewFailure{ViewError::below_level});
    d.render_now();
    auto v = view_of(d.surface, d.options.scale, region);
    if (!v) return std::unexpected(v.error());
    if (auto saved = mlibs::image::save_png(file, *v); !saved) return std::unexpected(ViewFailure{ViewError::write_failed, saved.error()});
    return {};
}

void Headless::record(std::optional<Rect> region) {
    Impl& d = *impl_;
    if (d.options.level < HeadlessLevel::pixels) return;
    d.render_now();
    if (d.recording.empty()) d.recording_region = region;
    auto v = view_of(d.surface, d.options.scale, d.recording_region);
    if (!v) return;
    mlibs::image::Image img;
    img.width = v->width;
    img.height = v->height;
    img.alpha = mlibs::image::Alpha::premultiplied;
    img.rgba.resize(static_cast<std::size_t>(v->width) * v->height * 4);
    for (int y = 0; y < v->height; ++y)
        std::memcpy(img.rgba.data() + static_cast<std::size_t>(y) * v->width * 4, v->rgba + static_cast<std::size_t>(y) * v->stride, static_cast<std::size_t>(v->width) * 4);
    d.recording.push_back(std::move(img));
}

std::size_t Headless::recorded() const noexcept { return impl_->recording.size(); }

std::expected<void, ViewFailure> Headless::save_recording(const std::filesystem::path& file, RecordingOptions options) {
    Impl& d = *impl_;
    if (d.recording.empty()) return std::unexpected(ViewFailure{ViewError::nothing_recorded});
    std::vector<mlibs::image::View> views;
    for (const auto& img : d.recording) views.push_back(mlibs::image::view(img));
    // The format by the file's extension, in any case.
    const std::u8string ext = file.extension().u8string();
    const auto lower = [](char8_t a) { return a >= u8'A' && a <= u8'Z' ? static_cast<char8_t>(a - u8'A' + u8'a') : a; };
    const bool webp = std::ranges::equal(ext, std::u8string_view(u8".webp"), {}, lower);
    auto r = webp ? mlibs::image::save_animated_webp(file, views, options)
                  : mlibs::image::save_apng(file, views, {.delay_num = options.delay_num, .delay_den = options.delay_den, .loops = options.loops});
    d.recording.clear();
    if (!r) return std::unexpected(ViewFailure{ViewError::write_failed, r.error()});
    return {};
}

NodeId Headless::node_at_pixel(Point p) {
    Impl& d = *impl_;
    d.render_now();
    const int x = static_cast<int>(p.x * d.options.scale), y = static_cast<int>(p.y * d.options.scale);
    if (x < 0 || y < 0 || x >= d.surface.width() || y >= d.surface.height()) return {};
    return d.runtime->node_at_index(d.window.at(x, y).object);
}

agent::CaptureFn Headless::capture() {
    return [this](Rect region) { return png(region); };
}

agent::CaptureSvgFn Headless::capture_svg() {
    return [this](Rect region) { return svg(region); };
}

std::expected<agent::VectorCapture, ViewFailure> Headless::svg(std::optional<Rect> region) {
    Impl& d = *impl_;
    const mrender::Resources resources{&d.runtime->images(), d.glyphs.get()};
    return agent::vector_capture(*d.runtime, resources, region.value_or(Rect{0, 0, d.options.size.width, d.options.size.height}), d.options.scale,
                                 d.options.background);
}

}  // namespace omui
