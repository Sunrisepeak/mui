// omui.viewdoc.design: documents drawn (see stage.cppm).
module omui.viewdoc.design;

import std;
import mlibs.i18n;
import mlibs.json;
import mlibs.log;
import mlibs.text;
import mrender.vector;
import mrender.raster;
import mrender.text;
import mrender.frame;
import meng.agent;
import omui.core;
import omui.view;
import omui.theme;
import omui.theme.default_theme;
import omui.viewdoc;

namespace omui::viewdoc::design {

namespace {

namespace agent = meng::agent;
using mlibs::geom::Affine;

constexpr double label_height = 22, gap = 16;
constexpr std::size_t kept_stages = 12;
constexpr Color board_colour = Color::hex(0xc8c8ce);
constexpr mlibs::log::Log log{"viewdoc.design"};

// A state mounted in a runtime of its own, its clock stepped by hand (60 frames a second) and its pixels drawn by the
// CPU reference. No host: a host is a program's to choose, with its text measure.
class Mounted {
public:
    Mounted(mlibs::text::FontCollection& fonts, mrender::GlyphSource& glyphs, Size size, float scale, bool still) : glyphs_(&glyphs), scale_(scale) {
        RuntimeOptions options;
        options.fonts = &fonts;
        options.size = size;
        options.scale = scale;
        options.reduce_motion = still;
        options.complete_frames = true;
        runtime_ = std::make_unique<Runtime>(std::move(options));
        runtime_->set_renderer("cpu");
        surface_ = mrender::raster::Surface(static_cast<int>(std::lround(size.width * scale)), static_cast<int>(std::lround(size.height * scale)));
    }

    Runtime& runtime() { return *runtime_; }
    void step() {
        FrameInput input;
        input.time = seconds(static_cast<double>(frames_++) / 60.0);
        last_ = runtime_->frame(input);
    }
    void advance(seconds duration) {
        const seconds end = now() + duration;
        do step();
        while (now() < end);
    }
    // Until nothing moves and no timer is due within `limit`.
    void settle(seconds limit) {
        const seconds end = now() + limit;
        do step();
        while ((last_.animating || (last_.next_work && *last_.next_work <= end)) && now() < end);
    }
    const mrender::raster::Surface& pixels() {
        const mrender::DisplayList& list = runtime_->display_list();
        const std::uint64_t key = mrender::frame_key(list, runtime_->images());
        if (drawn_ != key) {
            const mrender::FrameLayer layer{.name = "ui", .list = &list, .resources = {&runtime_->images(), glyphs_}, .scale = scale_, .object_ids = true};
            mrender::FrameOptions how;
            how.external = [this](std::uint64_t number) { return runtime_->picture(number); };
            (void)frame_.render({&layer, 1}, surface_, how);
            drawn_ = key;
        }
        return surface_;
    }
    // What drew the pixel at a point of the state; none where nothing did.
    NodeId node_at_pixel(Point at) {
        pixels();
        const int x = static_cast<int>(at.x * scale_), y = static_cast<int>(at.y * scale_);
        if (x < 0 || y < 0 || x >= surface_.width() || y >= surface_.height()) return {};
        return runtime_->node_at_index(frame_.at(x, y).object);
    }

private:
    seconds now() const { return seconds(static_cast<double>(std::max<std::int64_t>(0, frames_ - 1)) / 60.0); }

    std::unique_ptr<Runtime> runtime_;
    mrender::GlyphSource* glyphs_;
    float scale_;
    mrender::CpuFrame frame_;
    mrender::raster::Surface surface_;
    std::optional<std::uint64_t> drawn_;  // the list the surface shows
    FrameOutput last_;
    std::int64_t frames_ = 0;
};

std::unique_ptr<mlibs::text::FontCollection> default_fonts() {
    auto fonts = std::make_unique<mlibs::text::FontCollection>();
    if (const auto loaded = fonts->add_defaults(); !loaded) log.warn("the default fonts did not load: {}", loaded.error());
    return fonts;
}

// Where each state's tile is on the board, at scale 1.
struct Tile {
    double x = 0, y = 0, width = 0, height = 0;  // of the state's own area (its name above it)
};
struct Layout {
    std::vector<Tile> tiles;
    double width = 0, height = 0;
};
Layout layout(const Scene& scene) {
    const std::size_t count = scene.states.size();
    double width = 0, height = 0;
    for (const Fixture& state : scene.states) width = std::max(width, state.width), height = std::max(height, state.height);
    const double named = count > 1 ? label_height : 0;
    // As many beside each other as make the whole nearest to a screen's shape: bars one under another, cards in rows.
    const auto rows_of = [&](std::size_t columns) { return (count + columns - 1) / columns; };
    std::size_t columns = 1;
    double least = std::numeric_limits<double>::infinity();
    for (std::size_t each = 1; each <= std::max<std::size_t>(count, 1); ++each) {
        const double off = std::abs(std::log(static_cast<double>(each) * (width + gap) / (static_cast<double>(std::max<std::size_t>(rows_of(each), 1)) * (height + named + gap)) / 1.6));
        if (off < least) least = off, columns = each;
    }
    const std::size_t rows = rows_of(columns);
    Layout out;
    for (std::size_t index = 0; index < count; ++index)
        out.tiles.push_back({static_cast<double>(index % columns) * (width + gap), static_cast<double>(index / columns) * (height + named + gap) + named,
                             scene.states[index].width, scene.states[index].height});
    out.width = static_cast<double>(columns) * (width + gap) - gap;
    out.height = static_cast<double>(std::max<std::size_t>(rows, 1)) * (height + named + gap) - gap;
    return out;
}

// A state's language while it is mounted or drawn: this thread's alone, the window beside it speaks its person's.
class Spoken {
public:
    explicit Spoken(const std::string& language) {
        if (const auto locale = language.empty() ? std::nullopt : std::optional(mlibs::i18n::Locale::parse(language)); locale && *locale) here_.emplace(languages(), std::vector{**locale});
    }

private:
    std::optional<Languages::Here> here_;
};

Value empty_of(std::string_view type) {
    if (type == "bool") return Value(false);
    if (type == "int") return Value(std::int64_t{0});
    if (type == "double") return Value(0.0);
    if (type == "string") return Value("");
    if (type == "list") return Value(Value::List{});
    if (type == "map") return Value(Value::Map{});
    return Value();
}

}  // namespace

struct Stages::Impl {
    // One state of a document, mounted.
    struct Stage {
        std::unique_ptr<Mounted> host;
        std::optional<View> view;
        std::uint64_t document = 0, state = 0;
        double time = 0, scale = 1;
        std::string problem;  // why the latest text is not what is shown
        std::string failed;   // … why the text `document` names did not load
        std::string declares;
        std::uint64_t used = 0, revision = 0;  // `revision`: another each time what it shows is another
    };
    std::vector<std::string> theme;
    std::unique_ptr<mlibs::text::FontCollection> fonts = default_fonts();
    std::unique_ptr<mrender::text::GlyphCache> glyphs = std::make_unique<mrender::text::GlyphCache>(*fonts);
    std::map<std::string, Stage, std::less<>> stages;
    std::map<std::string, std::unique_ptr<Mounted>, std::less<>> labels;
    mrender::DisplayList board;
    std::string board_of;  // what the board was made of
    std::uint64_t uses = 0;

    static std::uint64_t hashed(std::string_view text) { return std::hash<std::string_view>{}(text); }

    void themed(Runtime& runtime, const std::vector<std::string>& layers) {
        if (!layers.empty()) (void)theme::apply(runtime, layers);  // one the program's library has not: its own look
    }

    std::map<std::string, Value> models_of(const Value& data);

    // What a document declares that its host gives: signals and models. A text that declares the same reloads in place.
    static std::string declared(std::string_view json) {
        const auto read = mlibs::json::Document::parse(json, "view");
        if (!read) return {};
        const auto root = read->root();
        const auto body = root["view"] ? root["view"] : root["component"];
        return std::format("{}\n{}", body["signals"] ? body["signals"].dump() : std::string(), body["models"] ? body["models"].dump() : std::string());
    }

    // The state's stage, brought up to the document's latest text.
    // `scale`: none, whatever it was drawn at.
    Stage& stage(const Scene& scene, const Fixture& state, double time, std::optional<double> asked) {
        const std::string key = scene.stem + "\n" + state.name;
        // Made again where the person's language or the words are others too.
        const std::uint64_t said = hashed(std::format("{}\n{}\n{}\n{}\n{}", state.data, state.language, state.width, state.height, languages().generation())) ^
                                   hashed(std::accumulate(state.theme.begin(), state.theme.end(), std::string()));
        const std::uint64_t document = hashed(scene.json);
        Stage& out = stages[key];
        out.used = ++uses;
        const double scale = asked.value_or(out.host ? out.scale : state.scale);
        const bool same = out.host && out.state == said && out.scale == scale && time >= out.time;
        if (scene.json.empty()) {  // it does not read: what is shown stays
            out.problem = scene.problem;
            if (same && time > out.time && out.view) advance(out, state, time);
            return out;
        }
        if (same && out.document == document) {
            out.problem = out.failed;
            if (time > out.time && out.view) advance(out, state, time);
            return out;
        }
        const Spoken spoken(state.language);
        const std::string declares = declared(scene.json);
        out.revision = ++uses;
        out.document = document;
        if (same && out.view && time == out.time && declares == out.declares) {
            const auto reloaded = out.view->reload(scene.json);
            out.problem = out.failed = reloaded ? std::string() : reloaded.error().front().text(scene.file);
            out.host->step();
            out.host->settle(seconds(2));
            return out;
        }
        if (const auto built = build(out, scene, state, time, scale)) {
            out.problem = out.failed = {};
            out.time = time;
            out.state = said;
            out.scale = scale;
            out.declares = declares;
        } else {
            out.problem = out.failed = built.error();
        }
        trim(key);
        return out;
    }

    // Its moment goes on.
    void advance(Stage& out, const Fixture& state, double time) {
        const Spoken spoken(state.language);
        out.host->advance(seconds(time - out.time));
        out.time = time;
        out.revision = ++uses;
    }

    // The document mounted anew; what was shown stays where it does not load.
    std::expected<void, std::string> build(Stage& out, const Scene& scene, const Fixture& state, double time, double scale) {
        auto host = std::make_unique<Mounted>(*fonts, *glyphs, Size{static_cast<float>(state.width), static_cast<float>(state.height)}, static_cast<float>(scale),
                                              time == 0);
        Runtime& runtime = host->runtime();
        themed(runtime, state.theme.empty() ? theme : state.theme);
        const auto data = parse_json(state.data);
        const Value given = data ? *data : Value();
        const auto read = viewdoc::read(scene.json, {.file = scene.file});
        if (!read.document)
            return std::unexpected(read.diagnostics.empty() ? std::string("does not read") : read.diagnostics.front().text(scene.file));
        for (const auto& [name, rows] : read.document->models) {
            const Value* list = given.get("models") ? given.get("models")->get(name) : nullptr;
            if (!list || !list->list()) continue;
            std::vector<Row> made;
            for (const Value& one : *list->list()) {
                const Value* key = one.get("key");
                made.push_back({key ? std::string(key->as_string()) : std::to_string(made.size()), one});
            }
            (void)runtime.model(name).push(std::move(made));
        }
        // The view keeps this and asks it again when it reloads: it holds what it reads.
        const auto provide = [document = *read.document, given](std::string_view name) -> std::optional<Signal<Value>> {
            const SignalDecl* declared = document.signal(name);
            if (!declared) return std::nullopt;
            const Value* value = given.get("signals") ? given.get("signals")->get(name) : nullptr;
            if (value)
                if (auto made = coerce(declared->type, *value)) return Signal<Value>(std::move(*made));
            return Signal<Value>(empty_of(declared->type));
        };
        auto view = View::load(runtime, scene.json, {.file = scene.file, .provide = provide, .alone = true});
        if (!view) return std::unexpected(view.error().front().text(scene.file));
        out.view.reset();  // before the runtime it is mounted in
        out.host = std::move(host);
        out.view.emplace(std::move(*view));
        out.view->mount(runtime, "main");
        out.host->step();
        if (time > 0) out.host->advance(seconds(time));
        else out.host->settle(seconds(2));
        return {};
    }

    // Stages are kept for the states last shown.
    void trim(const std::string& keep) {
        while (stages.size() > kept_stages) {
            auto oldest = stages.end();
            for (auto at = stages.begin(); at != stages.end(); ++at)
                if (at->first != keep && (oldest == stages.end() || at->second.used < oldest->second.used)) oldest = at;
            stages.erase(oldest);
        }
    }

    // A line of text drawn by the runtime: a state's name, or why a text is not shown.
    Mounted& label(const std::string& text, double width, double scale, bool warning) {
        const std::string key = std::format("{}\n{}\n{}\n{}", text, width, scale, warning);
        if (const auto found = labels.find(key); found != labels.end()) return *found->second;
        if (labels.size() > 32) labels.clear();
        auto host = std::make_unique<Mounted>(*fonts, *glyphs, Size{static_cast<float>(width), static_cast<float>(label_height)}, static_cast<float>(scale), true);
        const std::string json = std::format(R"({{"omui":"0.1","view":{{"root":{{"type":"box","props":{{"background":{},"padding":3}},"children":[{{"type":"text","props":{{"text":{},"style":"caption"}}}}]}}}}}})",
                                             agent::json_text(warning ? "#fde8e8" : "#00000000"), agent::json_text(text));
        if (auto view = View::load(host->runtime(), json)) view->mount(host->runtime(), "main");
        host->settle(seconds(1));
        return *labels.emplace(key, std::move(host)).first->second;
    }
};

Stages::Stages(std::vector<std::string> theme) : impl_(std::make_unique<Impl>()) {
    install_drawing();  // what a state's pixels need, where the program installed none
    (void)themes::add_default();  // `light` and `dark`, which a state may name (there already: no matter)
    impl_->theme = std::move(theme);
}
Stages::~Stages() = default;

std::pair<double, double> Stages::extent(const Scene& scene) {
    const Layout made = layout(scene);
    return {made.width, made.height};
}

namespace {

// A premultiplied surface over the board's pixels at (x, y).
void composite(std::string& bytes, int width, int height, const mrender::raster::Surface& surface, int x, int y) {
    for (int row = std::max(0, -y); row < surface.height() && y + row < height; ++row) {
        const auto* from = surface.row(row);
        auto* into = reinterpret_cast<std::uint8_t*>(bytes.data()) + (static_cast<std::size_t>(y + row) * width + std::max(x, 0)) * 4;
        for (int column = std::max(0, -x); column < surface.width() && x + column < width; ++column, into += 4) {
            const auto& one = from[column];
            const unsigned under = 255u - one.a;
            into[0] = static_cast<std::uint8_t>(one.r + (into[0] * under + 127) / 255);
            into[1] = static_cast<std::uint8_t>(one.g + (into[1] * under + 127) / 255);
            into[2] = static_cast<std::uint8_t>(one.b + (into[2] * under + 127) / 255);
            into[3] = 255;
        }
    }
}

void fill(std::string& bytes, int width, int height, int x, int y, int w, int h, Color colour) {
    const auto bytes4 = colour.with_alpha(1).premultiplied8();
    const std::array<char, 4> value{static_cast<char>(bytes4[0]), static_cast<char>(bytes4[1]), static_cast<char>(bytes4[2]), static_cast<char>(255)};
    for (int row = std::max(0, y); row < std::min(height, y + h); ++row)
        for (int column = std::max(0, x); column < std::min(width, x + w); ++column)
            std::ranges::copy(value, bytes.begin() + (static_cast<std::size_t>(row) * width + column) * 4);
}

// A list another renderer draws with its own fonts and pictures: glyphs as their outlines, its own nodes' marks left out.
std::expected<void, std::string> portable(const mrender::DisplayList& from, mrender::DisplayList& into, mrender::GlyphSource& glyphs) {
    for (const mrender::Command& command : from.commands()) {
        if (const auto* run = std::get_if<mrender::DrawGlyphs>(&command)) {
            if (run->paint.kind != mrender::Paint::Kind::solid) return std::unexpected(std::string("a text is painted with a gradient or a picture"));
            for (std::size_t index = 0; index < run->glyphs.size(); ++index) {
                const mrender::Glyph& glyph = run->glyphs[index];
                const mrender::GlyphStyle style = run->styles.empty() ? mrender::GlyphStyle{} : run->styles[index];
                const auto outline = glyphs.outline(run->font, glyph.id);
                if (style.opacity <= 0 || outline.verbs.empty()) continue;
                mrender::Paint paint = run->paint;
                paint.color.a = paint.color.a * style.opacity;
                into.push_transform(Affine::translate(run->origin.x + glyph.position.x, run->origin.y + glyph.position.y) * style.transform *
                                    Affine::scale(run->size, run->size));
                into.append_command(mrender::FillPath{outline, mrender::FillRule::nonzero, paint});
                into.pop_transform();
            }
            continue;
        }
        if (std::holds_alternative<mrender::DrawImage>(command) || std::holds_alternative<mrender::ExternalTexture>(command))
            return std::unexpected(std::string("it shows a picture"));
        if (std::holds_alternative<mrender::BeginNode>(command) || std::holds_alternative<mrender::EndNode>(command) ||
            std::holds_alternative<mrender::NodeFrame>(command) || std::holds_alternative<mrender::ReferenceBox>(command) ||
            std::holds_alternative<mrender::BeginPart>(command) || std::holds_alternative<mrender::EndPart>(command))
            continue;
        into.append_command(command);
    }
    return {};
}

}  // namespace

std::expected<agent::Picture, std::string> Stages::picture(const Scene& scene, double time, double scale) {
    if (scene.states.empty()) return std::unexpected(std::string("no state to show"));
    const Layout made = layout(scene);
    const auto pixels = [&](double value) { return static_cast<int>(std::lround(value * scale)); };
    const int width = pixels(made.width), height = pixels(made.height);
    if (width <= 0 || height <= 0 || static_cast<std::int64_t>(width) * height > 64'000'000) return std::unexpected(std::string("the picture would be too large"));
    agent::Picture out{.format = std::string(agent::rgba8), .width = static_cast<std::uint32_t>(width), .height = static_cast<std::uint32_t>(height), .bytes = {}};
    out.bytes.assign(static_cast<std::size_t>(width) * height * 4, '\0');
    fill(out.bytes, width, height, 0, 0, width, height, board_colour);
    for (std::size_t index = 0; index < scene.states.size(); ++index) {
        const Fixture& state = scene.states[index];
        const Tile& tile = made.tiles[index];
        Impl::Stage& stage = impl_->stage(scene, state, time, scale);
        if (!stage.view) {
            if (scene.states.size() == 1) return std::unexpected(stage.problem);
        } else {
            const Spoken spoken(state.language);
            fill(out.bytes, width, height, pixels(tile.x), pixels(tile.y), pixels(tile.width), pixels(tile.height),
                 stage.host->runtime().theme().color("background", Color::white()));
            composite(out.bytes, width, height, stage.host->pixels(), pixels(tile.x), pixels(tile.y));
        }
        if (scene.states.size() > 1)
            composite(out.bytes, width, height, impl_->label(state.name, tile.width, scale, false).pixels(), pixels(tile.x), pixels(tile.y - label_height));
        if (!stage.problem.empty())
            composite(out.bytes, width, height, impl_->label(stage.problem.substr(0, stage.problem.find('\n')), tile.width, scale, true).pixels(), pixels(tile.x),
                      pixels(tile.y));
    }
    return out;
}

std::expected<Shown, std::string> Stages::display(const Scene& scene, double time) {
    if (scene.states.empty()) return std::unexpected(std::string("no state to show"));
    const Layout made = layout(scene);
    // The same states showing the same: the list made of them last is the list.
    std::string of;
    for (const Fixture& state : scene.states) {
        const Impl::Stage& stage = impl_->stage(scene, state, time, std::nullopt);
        of += std::format("{}\n{}\n{}\n{};", state.name, stage.revision, stage.problem, static_cast<bool>(stage.view));
    }
    if (of == impl_->board_of && !impl_->board.empty()) return Shown{&impl_->board, made.width, made.height, board_colour};
    impl_->board_of.clear();
    impl_->board.clear();
    for (std::size_t index = 0; index < scene.states.size(); ++index) {
        const Fixture& state = scene.states[index];
        const Tile& tile = made.tiles[index];
        Impl::Stage& stage = impl_->stage(scene, state, time, std::nullopt);
        const auto placed = [&](double x, double y, const mrender::DisplayList& list) {
            impl_->board.push_transform(Affine::translate(static_cast<float>(x), static_cast<float>(y)));
            auto done = portable(list, impl_->board, *impl_->glyphs);
            impl_->board.pop_transform();
            return done;
        };
        if (!stage.view) {
            if (scene.states.size() == 1) return std::unexpected(stage.problem);
        } else {
            const Spoken spoken(state.language);
            impl_->board.fill_rect({static_cast<float>(tile.x), static_cast<float>(tile.y), static_cast<float>(tile.width), static_cast<float>(tile.height)},
                                   stage.host->runtime().theme().color("background", Color::white()));
            if (const auto done = placed(tile.x, tile.y, stage.host->runtime().display_list()); !done) return std::unexpected(done.error());
        }
        if (scene.states.size() > 1)
            if (const auto done = placed(tile.x, tile.y - label_height, impl_->label(state.name, tile.width, 1, false).runtime().display_list()); !done)
                return std::unexpected(done.error());
        if (!stage.problem.empty())
            if (const auto done = placed(tile.x, tile.y, impl_->label(stage.problem.substr(0, stage.problem.find('\n')), tile.width, 1, true).runtime().display_list()); !done)
                return std::unexpected(done.error());
    }
    impl_->board_of = std::move(of);
    return Shown{&impl_->board, made.width, made.height, board_colour};
}

std::expected<std::vector<std::string>, std::string> Stages::at(const Scene& scene, double x, double y, double time) {
    const Layout made = layout(scene);
    std::vector<std::string> out;
    for (std::size_t index = 0; index < scene.states.size(); ++index) {
        const Tile& tile = made.tiles[index];
        if (x < tile.x || y < tile.y || x >= tile.x + tile.width || y >= tile.y + tile.height) continue;
        Impl::Stage& stage = impl_->stage(scene, scene.states[index], time, std::nullopt);
        if (!stage.view) return std::unexpected(stage.problem);
        const Spoken spoken(scene.states[index].language);
        Runtime& runtime = stage.host->runtime();
        const Point point{static_cast<float>(x - tile.x), static_cast<float>(y - tile.y)};
        // What was drawn there; between a text's glyphs that is what holds it, so the deepest box there.
        NodeId node = stage.host->node_at_pixel(point);
        const NodeId hit = runtime.hit_test(point);
        for (NodeId up = hit; runtime.valid(up); up = runtime.parent(up))
            if (up == node) {
                node = hit;
                break;
            }
        if (!runtime.valid(node)) node = hit;
        for (; runtime.valid(node); node = runtime.parent(node)) {
            const std::string built(runtime.built_at(node));
            if ((built == scene.stem || built.starts_with(scene.stem + "/")) && !std::ranges::contains(out, built)) out.push_back(built);
        }
        break;
    }
    return out;
}

std::expected<std::vector<agent::DesignBox>, std::string> Stages::boxes(const Scene& scene, double time) {
    if (scene.states.empty()) return std::unexpected(std::string("no state to show"));
    const Layout made = layout(scene);
    std::vector<agent::DesignBox> out;
    std::unordered_map<std::string, std::size_t> found;
    // Each where the first state that shows it has it: what only some states have is there in those.
    for (std::size_t index = 0; index < scene.states.size(); ++index) {
        Impl::Stage& stage = impl_->stage(scene, scene.states[index], time, std::nullopt);
        if (!stage.view) {
            if (index == 0) return std::unexpected(stage.problem);
            continue;
        }
        const Spoken spoken(scene.states[index].language);
        Runtime& runtime = stage.host->runtime();
        const Tile& tile = made.tiles[index];
        runtime.walk([&](NodeId node, int) {
            const std::string built(runtime.built_at(node));
            if (!built.starts_with(scene.stem + "/")) return;
            const auto [at, first] = found.try_emplace(built, out.size());
            const Rect bounds = runtime.bounds(node);
            if (!first && (out[at->second].width > 0 || bounds.width <= 0)) return;
            agent::DesignBox box{.address = built, .label = built.substr(built.rfind('/') + 1), .x = tile.x + bounds.x, .y = tile.y + bounds.y,
                                 .width = bounds.width, .height = bounds.height, .moves = {}, .sizes = {}};
            if (first) out.push_back(std::move(box));
            else out[at->second] = std::move(box);
        });
    }
    return out;
}

std::optional<std::string> Stages::now(const Scene& scene, std::string_view address, std::string_view property) {
    if (scene.states.empty()) return std::nullopt;
    Impl::Stage& stage = impl_->stage(scene, scene.states.front(), 0, std::nullopt);
    if (!stage.view) return std::nullopt;
    const Spoken spoken(scene.states.front().language);
    Runtime& runtime = stage.host->runtime();
    std::optional<std::string> out;
    runtime.walk([&](NodeId node, int) {
        if (out || runtime.built_at(node) != address) return;
        const Value value = runtime.get(node, property);
        if (!value.is_null()) out = value.json();
    });
    return out;
}

}  // namespace omui::viewdoc::design
