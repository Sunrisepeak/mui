// omui.ui.timeline:sheet (sheet.cppm): the dope sheet — its view, a person's gestures and keys, an agent's actions.
module omui.ui.timeline;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :lanes;

namespace omui {

namespace {

constexpr float key_half = 5, hit_key = 8;

[[nodiscard]] spec::Rect in_window(const Rect& node, const Rect& part) { return {node.x + part.x, node.y + part.y, part.width, part.height}; }
[[nodiscard]] std::optional<double> number_of(const Value& value) {
    if (!value.is_number() || !std::isfinite(value.as_double())) return std::nullopt;
    return value.as_double();
}
[[nodiscard]] Value addresses_value(std::span<const dope::Address> chosen) {
    Value::List out;
    for (const dope::Address& address : chosen) out.emplace_back(dope::address_of(address));
    return Value(std::move(out));
}
[[nodiscard]] std::vector<dope::Address> addresses_of(const Value& value) {
    std::vector<dope::Address> out;
    if (const Value::List* list = value.list())
        for (const Value& item : *list)
            if (const auto address = dope::parse_address(item.as_string())) out.push_back(*address);
    return out;
}
// Round seconds for a reader: a frame's worth of digits.
[[nodiscard]] std::string seconds_text(double seconds) { return std::format("{:.3f} s", seconds); }

}  // namespace

void DopeSheet::mounted() { read(); }

void DopeSheet::prop_changed(DopeSheetProp p) {
    if (p == DopeSheetProp::rows) read();
    if (p == DopeSheetProp::selected) chosen_ = dope::valid(rows_, addresses_of(props.selected));
    changed();
}

void DopeSheet::read() {
    problem_.clear();
    drag_ = {};
    auto read_rows = dope::read(props.rows);
    if (!read_rows) {
        rows_ = {};
        problem_ = std::move(read_rows.error());
    } else {
        rows_ = std::move(*read_rows);
    }
    chosen_ = dope::valid(rows_, addresses_of(props.selected));
}

void DopeSheet::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size DopeSheet::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    drawn_ = {width.value_or(640), height.value_or(ruler + row_height * static_cast<float>(std::max<std::size_t>(rows_.size(), 3)) + 8)};
    return drawn_;
}

float DopeSheet::x_of(double seconds) const noexcept {
    const auto [start, end] = range();
    return names_width_ + static_cast<float>((seconds - start) / (end - start)) * std::max(drawn_.width - names_width_, 1.0f);
}

double DopeSheet::time_at(float x) const noexcept {
    const auto [start, end] = range();
    return start + static_cast<double>(x - names_width_) / std::max(drawn_.width - names_width_, 1.0f) * (end - start);
}

std::optional<std::size_t> DopeSheet::row_at(float y) const noexcept {
    if (y < ruler) return std::nullopt;
    const auto index = static_cast<std::size_t>((y - ruler) / row_height);
    return index < shown().size() ? std::optional(index) : std::nullopt;
}

std::optional<Point> DopeSheet::position_of(std::string_view text) const {
    const auto address = dope::parse_address(text);
    if (!address) return std::nullopt;
    const dope::Rows& rows = shown();
    for (std::size_t index = 0; index < rows.size(); ++index)
        if (rows[index].id == address->row && address->key < rows[index].keys.size())
            return Point{x_of(rows[index].keys[address->key].at), ruler + row_height * (static_cast<float>(index) + 0.5f)};
    return std::nullopt;
}

std::optional<dope::Address> DopeSheet::hit(Point at) const {
    const auto row = row_at(at.y);
    if (!row || at.x < names_width_) return std::nullopt;
    const dope::Row& found = shown()[*row];
    std::optional<dope::Address> best;
    float nearest = hit_key;
    for (std::size_t key = 0; key < found.keys.size(); ++key)
        if (const float away = std::abs(x_of(found.keys[key].at) - at.x); away <= nearest) nearest = away, best = dope::Address{found.id, key};
    return best;
}

std::pair<double, double> DopeSheet::range() const noexcept {
    const auto time = [](double given, double otherwise) { return std::isfinite(given) ? std::clamp(given, -lanes::time_most, lanes::time_most) : otherwise; };
    const double start = time(props.start, 0), end = time(props.end, start + 10);
    return {start, std::max(end, start + 1e-3)};
}

double DopeSheet::rate() const noexcept { return std::isfinite(props.rate) && props.rate > 0 ? std::min(props.rate, lanes::rate_most) : 0.0; }

void DopeSheet::write_view(double start, double end) {
    if (!(end > start) || !std::isfinite(start) || !std::isfinite(end)) return;
    write_start(start);
    write_end(end);
    changed();
}

void DopeSheet::choose(std::vector<dope::Address> chosen) {
    chosen_ = dope::valid(rows_, chosen);
    write_selected(addresses_value(chosen_));
    changed();
}

// ── The view ──

void DopeSheet::paint(PaintContext& ctx) const {
    drawn_ = ctx.size;
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const dope::Rows& rows = shown();
    const std::vector<dope::Address>& chosen = drag_.editing ? preview_chosen_ : chosen_;
    const Color surface = theme.color("surface_variant"), border = theme.color("border"), ink = theme.color("text"), muted = theme.color("text_muted"),
                accent = theme.color("accent");
    const Rect whole{0, 0, ctx.size.width, ctx.size.height};
    out.fill_round_rect(whole, CornerRadii::all(6), mrender::Paint::solid(surface));
    out.push_clip(whole);
    std::size_t label = 0;
    const auto say = [&](std::string words, Point left_middle, Color colour, float width) {
        if (label >= labels_.size()) labels_.emplace_back();
        parts::Label& one = labels_[label++];
        one.set_style("caption");
        one.set_max_lines(1);
        one.set_text(std::move(words));
        const Size size = one.measure(ctx.services, colour, width);
        one.paint(ctx, {left_middle.x, left_middle.y - size.height / 2}, colour);
    };
    // The names' width: what the longest asks for, within its bounds.
    names_.resize(rows.size());
    float widest = 0;
    for (std::size_t index = 0; index < rows.size(); ++index) {
        names_[index].set_style("caption");
        names_[index].set_max_lines(1);
        names_[index].set_text(rows[index].name.empty() ? rows[index].id : rows[index].name);
        widest = std::max(widest, names_[index].measure(ctx.services, ink).width);
    }
    names_width_ = std::clamp(widest + 20, header, std::max(header, std::min(280.0f, ctx.size.width * 0.4f)));
    // The ruler: a line and a number at round seconds, ticks at frames when they are far enough apart.
    ctx.part({.role = "ruler", .reference = "ruler", .allocation = {0, 0, ctx.size.width, ruler}}, [&] {
        out.fill_rect({names_width_, ruler - 1, ctx.size.width - names_width_, 1}, border, mrender::PixelAlign::device);
        // The finest round step whose numbers are 56 pixels apart at least.
        const auto [start, end] = range();
        double step = 60;
        for (const double each : {0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0})
            if (x_of(start + each) - x_of(start) >= 56) {
                step = each;
                break;
            }
        while (x_of(start + step) - x_of(start) < 56) step *= 2;  // a range of days
        for (double t = std::ceil(start / step) * step; t <= end + 1e-9; t += step) {
            const float x = x_of(t);
            out.fill_rect({std::round(x), ruler - 7, 1, 7}, muted, mrender::PixelAlign::device);
            say(std::format("{}s", std::round(t * 100) / 100), {x + 3, ruler / 2 - 2}, muted, 60);
        }
        if (const double frames = rate(); frames > 0 && (x_of(start + 1 / frames) - x_of(start)) >= 6)
            for (double t = std::ceil(start * frames) / frames; t <= end; t += 1 / frames)
                out.fill_rect({std::round(x_of(t)), ruler - 3, 1, 3}, border, mrender::PixelAlign::device);
    });
    // The rows: a band each, its name in the header, its keys as diamonds at their times.
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const dope::Row& row = rows[index];
        const float top = ruler + row_height * static_cast<float>(index), middle = top + row_height / 2;
        ctx.part({.role = "row", .id = row.id, .reference = row.id, .allocation = {0, top, ctx.size.width, row_height}}, [&] {
            if (index % 2 == 1) out.fill_rect({0, top, ctx.size.width, row_height}, border.with_alpha(0.25f));
            out.fill_rect({0, top + row_height - 1, ctx.size.width, 1}, border.with_alpha(0.6f), mrender::PixelAlign::device);
            const Color colour = row.locked ? muted : ink;
            Size size = names_[index].measure(ctx.services, colour);
            if (size.width > names_width_ - 12) size = names_[index].measure(ctx.services, colour, names_width_ - 12);  // cut, with an ellipsis
            names_[index].paint(ctx, {8, middle - size.height / 2}, colour);
        });
        for (std::size_t key = 0; key < row.keys.size(); ++key) {
            const dope::Address address{row.id, key};
            const bool on = std::ranges::contains(chosen, address);
            const float x = x_of(row.keys[key].at);
            if (x < names_width_ - key_half || x > ctx.size.width + key_half) continue;
            ctx.part({.role = "key", .id = dope::address_of(address), .reference = row.id, .allocation = {x - key_half, middle - key_half, 2 * key_half, 2 * key_half}}, [&] {
                if (hovered_ == address && !drag_.editing) {
                    mrender::Path halo;
                    halo.add_circle({x, middle}, key_half + 5);
                    out.fill_path(halo, mrender::FillRule::nonzero, mrender::Paint::solid(accent.with_alpha(0.24f)));
                }
                mrender::Path diamond;
                diamond.move_to({x, middle - key_half}).line_to({x + key_half, middle}).line_to({x, middle + key_half}).line_to({x - key_half, middle}).close();
                const Color colour = row.locked ? muted : on ? accent : ink;
                // A chosen key's ring is under its fill, so that it parts the key from what is beside it without
                // making the key smaller.
                if (on) out.stroke_path(diamond, {.width = 3, .join = mrender::LineJoin::round}, mrender::Paint::solid(surface));
                out.fill_path(diamond, mrender::FillRule::nonzero, mrender::Paint::solid(colour));
            });
        }
    }
    // The names' edge.
    out.fill_rect({names_width_ - 8, 0, 1, ctx.size.height}, border, mrender::PixelAlign::device);
    // The box being drawn over keys.
    if (drag_.boxing) {
        const Rect box{std::min(drag_.from.x, drag_.at.x), std::min(drag_.from.y, drag_.at.y), std::abs(drag_.at.x - drag_.from.x), std::abs(drag_.at.y - drag_.from.y)};
        ctx.part({.role = "box", .reference = "box", .allocation = box}, [&] {
            out.fill_rect(box, accent.with_alpha(0.12f));
            mrender::Path edge;
            edge.move_to({box.x, box.y}).line_to({box.x + box.width, box.y}).line_to({box.x + box.width, box.y + box.height}).line_to({box.x, box.y + box.height}).close();
            out.stroke_path(edge, {.width = 1}, mrender::Paint::solid(accent));
        });
    }
    if (!problem_.empty()) say(problem_, {names_width_ + 8, ruler + row_height / 2}, theme.color("danger"), ctx.size.width - names_width_ - 16);
    out.pop_clip();
}

// ── A person's gestures and keys ──

bool DopeSheet::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        const bool shift = key->mods.has(Modifier::shift);
        if (key->key == omui::Key::a && key->mods.has(primary_modifier())) {
            (void)services().perform(node(), "select_all", Value{});
            ctx.handled = true;
            return true;
        }
        if (key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::alt) || key->mods.has(Modifier::meta)) return false;
        int frames = 0;
        if (key->key == omui::Key::left) frames = shift ? -10 : -1;
        else if (key->key == omui::Key::right) frames = shift ? 10 : 1;
        else return false;
        if (chosen_.empty()) return false;
        (void)services().perform(node(), "nudge", Value{}.set("frames", frames));  // as the person: into the history
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        // As the wheel moves `tracks` and a canvas: a mouse's and Ctrl zoom, nearer as turned away; a trackpad's sideways goes along.
        if (wheel->precise && !wheel->mods.has(Modifier::ctrl) && !wheel->mods.has(Modifier::meta)) {
            if (std::abs(wheel->delta.x) <= std::abs(wheel->delta.y)) return false;
            const auto [start, end] = range();
            const double by = static_cast<double>(wheel->delta.x) * (end - start) / std::max(drawn_.width - names_width_, 1.0f);
            write_view(start + by, end + by);
        } else {
            const double at = time_at(ctx.local.x), factor = std::exp(-static_cast<double>(wheel->delta.y) * (wheel->precise ? 0.01 : 0.0025));
            const auto [start, end] = range();
            write_view(at - (at - start) / factor, at + (end - at) / factor);
        }
        ctx.handled = true;
        return true;
    }
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer) return false;
    const Point at = ctx.local;
    if (pointer->kind == PointerKind::down && pointer->button == MouseButton::left) {
        services().focus(node());
        drag_ = {};
        drag_.from = drag_.at = at;
        drag_.pressed = time_at(at.x);
        const auto found = hit(at);
        const bool shift = pointer->mods.has(Modifier::shift);
        if (!found) {
            // A box over keys: they are chosen when the hand lets go (with Shift, added to the choice).
            if (!shift) choose({});
            drag_.boxing = at.x >= names_width_ && at.y >= ruler;
            drag_.additive = shift;
            if (drag_.boxing) services().capture_pointer(node());
        } else {
            const bool locked = std::ranges::any_of(rows_, [&](const dope::Row& row) { return row.id == found->row && row.locked; });
            const bool already = std::ranges::contains(chosen_, *found);
            if (shift) {
                std::vector<dope::Address> next = chosen_;
                if (already) std::erase(next, *found);
                else next.push_back(*found);
                choose(std::move(next));
            } else if (!already) {
                choose({*found});
            }
            if (!props.disabled && !locked && std::ranges::contains(chosen_, *found)) {
                drag_.editing = true;
                drag_.scaling = pointer->mods.has(Modifier::alt);
                drag_.item = dope::address_of(*found);
                drag_.about = dope::span_of(rows_, chosen_).value_or(std::pair{0.0, 0.0}).first;
                preview_ = rows_;
                preview_chosen_ = chosen_;
                services().capture_pointer(node());
            }
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if (pointer->kind == PointerKind::leave || (pointer->kind == PointerKind::move && !drag_.editing && !drag_.boxing)) {
        const auto found = pointer->kind == PointerKind::leave || props.disabled ? std::nullopt : hit(at);
        if (found != hovered_) {
            hovered_ = found;
            ctx.repaint();
        }
        return false;
    }
    if (pointer->kind == PointerKind::move) {
        drag_.at = at;
        drag_.moved = drag_.moved || std::abs(at.x - drag_.from.x) >= 3 || std::abs(at.y - drag_.from.y) >= 3;
        if (drag_.editing) {
            const bool free = pointer->mods.has(primary_modifier());
            const double now = time_at(at.x);
            if (drag_.scaling) {
                const double from = drag_.pressed - drag_.about;
                drag_.factor = std::abs(from) > 1e-9 ? std::max((now - drag_.about) / from, 0.0) : 1.0;
                if (!free && rate() > 0) {
                    // The pressed time lands on a frame: the factor that puts it there.
                    const double target = dope::snap(drag_.about + from * drag_.factor, rate());
                    drag_.factor = std::abs(from) > 1e-9 ? std::max((target - drag_.about) / from, 0.0) : 1.0;
                }
                auto made = dope::scaled(rows_, chosen_, drag_.factor, drag_.about);
                preview_ = std::move(made.rows);
                preview_chosen_ = std::move(made.chosen);
                if (attached()) emit_changing(drag_.item, "scale_keys");
            } else {
                drag_.by = free ? now - drag_.pressed : dope::snap(now - drag_.pressed, rate());
                auto made = dope::moved(rows_, chosen_, drag_.by);
                preview_ = std::move(made.rows);
                preview_chosen_ = std::move(made.chosen);
                if (attached()) emit_changing(drag_.item, "move_keys");
            }
        }
        changed();
        ctx.handled = true;
        return true;
    }
    if ((pointer->kind == PointerKind::up || pointer->kind == PointerKind::cancel) && (drag_.editing || drag_.boxing)) {
        const Drag done = std::exchange(drag_, {});
        services().release_pointer();
        if (pointer->kind == PointerKind::up && done.boxing) {
            const auto first = row_at(std::max(std::min(done.from.y, done.at.y), ruler)), last = row_at(std::max(done.from.y, done.at.y));
            const std::size_t low = first.value_or(0), high = last.value_or(rows_.empty() ? 0 : rows_.size() - 1);
            std::vector<dope::Address> picked = dope::within(rows_, time_at(std::min(done.from.x, done.at.x)), time_at(std::max(done.from.x, done.at.x)), low, high);
            if (done.additive) picked.insert(picked.begin(), chosen_.begin(), chosen_.end());
            choose(std::move(picked));
        }
        // The gesture's edit made as the person's action: one entry of the history, as a key's or an agent's is.
        if (pointer->kind == PointerKind::up && done.editing && done.moved) {
            if (done.scaling) (void)services().perform(node(), "scale_keys", Value{}.set("factor", done.factor).set("about", done.about));
            else if (done.by != 0) (void)services().perform(node(), "move_keys", Value{}.set("by", done.by));
        }
        preview_ = {};
        preview_chosen_ = {};
        changed();
        ctx.handled = true;
        return true;
    }
    return false;
}

// ── An agent's actions (each a person's gesture too) ──

ActResult DopeSheet::edited(std::string what, dope::Moved after) {
    Value before = dope::write(rows_), chosen_before = addresses_value(chosen_);
    rows_ = std::move(after.rows);
    chosen_ = std::move(after.chosen);
    const Value now = dope::write(rows_);
    write_rows(now);
    write_selected(addresses_value(chosen_));
    if (attached()) emit_edited(now, what);  // its arguments by name: rows, what
    changed();
    return ActResult::done(Value(what)).undo_by("set_rows", Value{}.set("rows", Value{}.set("rows", std::move(before)).set("selected", std::move(chosen_before))));
}

ActResult DopeSheet::move_alone(const dope::Address& key, double seconds) {
    if (props.disabled) return ActResult::fail("the dope sheet is disabled: it shows the keys and takes no edit");
    const auto row = std::ranges::find(rows_, key.row, &dope::Row::id);
    if (row == rows_.end() || row->locked) return ActResult::fail(std::format("the row `{}` is locked: its keys are not moved", key.row));
    return edited("move_keys", dope::moved_alone(rows_, key, seconds, chosen_));
}

ActResult DopeSheet::select(ActContext&, const Value& items) {
    if (!items.is_null() && !items.list()) return ActResult::fail("`select` takes a list of keys' addresses: [\"opacity.k0\", \"opacity.k2\"]");
    const Value before = addresses_value(chosen_);
    choose(addresses_of(items));
    return ActResult::done(addresses_value(chosen_)).undo_by("select", Value{}.set("items", before));
}

ActResult DopeSheet::select_box(ActContext& ctx, const SelectBoxArgs& args) {
    const auto from = number_of(args.from), to = number_of(args.to), first = number_of(args.first_row), last = number_of(args.last_row);
    if (!from || !to || !first || !last || *first < 0 || *last < 0)
        return ActResult::fail("`select_box` takes two times and two rows' indices: {\"from\": 0.5, \"to\": 1.5, \"first_row\": 0, \"last_row\": 1}");
    const std::vector<dope::Address> picked = dope::within(rows_, *from, *to, static_cast<std::size_t>(*first), static_cast<std::size_t>(*last));
    return select(ctx, addresses_value(picked));
}

ActResult DopeSheet::select_all(ActContext& ctx) {
    std::vector<dope::Address> all;
    for (const dope::Row& row : rows_)
        if (!row.locked)
            for (std::size_t key = 0; key < row.keys.size(); ++key) all.push_back({row.id, key});
    return select(ctx, addresses_value(all));
}

ActResult DopeSheet::deselect(ActContext& ctx) { return select(ctx, Value(Value::List{})); }

ActResult DopeSheet::move_keys(ActContext&, const Value& by) {
    if (props.disabled) return ActResult::fail("the dope sheet is disabled: it shows the keys and takes no edit");
    const auto seconds = number_of(by);
    if (!seconds) return ActResult::fail("`move_keys` takes how far, in seconds: {\"by\": 0.5}");
    if (chosen_.empty()) return ActResult::fail("no key is chosen: `select` or `select_box` first");
    return edited("move_keys", dope::moved(rows_, chosen_, *seconds));
}

ActResult DopeSheet::scale_keys(ActContext&, const ScaleKeysArgs& args) {
    if (props.disabled) return ActResult::fail("the dope sheet is disabled: it shows the keys and takes no edit");
    const auto factor = number_of(args.factor), about = number_of(args.about);
    if (!factor || *factor <= 0 || !about) return ActResult::fail("`scale_keys` takes a factor above 0 and the time it scales about: {\"factor\": 2, \"about\": 0.5}");
    if (chosen_.empty()) return ActResult::fail("no key is chosen: `select` or `select_box` first");
    return edited("scale_keys", dope::scaled(rows_, chosen_, *factor, *about));
}

ActResult DopeSheet::nudge(ActContext& ctx, const Value& frames) {
    const auto count = number_of(frames);
    if (!count) return ActResult::fail("`nudge` takes whole frames: {\"frames\": -1}");
    return move_keys(ctx, Value(std::round(*count) / (rate() > 0 ? rate() : 30.0)));
}

ActResult DopeSheet::set_rows(ActContext&, const Value& given) {
    // The rows, and the choice with them when given as { rows, selected } (what takes an edit back exactly).
    const Value* rows = given.get("rows");
    const Value* selected = given.get("selected");
    auto read_rows = dope::read(rows ? *rows : given);
    if (!read_rows) return ActResult::fail(read_rows.error());
    std::vector<dope::Address> chosen = dope::valid(*read_rows, selected ? addresses_of(*selected) : chosen_);
    return edited("set_rows", dope::Moved{std::move(*read_rows), std::move(chosen)});
}

ActResult DopeSheet::zoom(ActContext&, const ZoomArgs& args) {
    const auto factor = number_of(args.factor), at = number_of(args.at);
    if (!factor || *factor <= 0 || !at) return ActResult::fail("`zoom` takes a factor above 0 and a time: {\"factor\": 2, \"at\": 1}");
    const auto [start, end] = range();
    write_view(*at - (*at - start) / *factor, *at + (end - *at) / *factor);
    return ActResult::done(Value{}.set("start", props.start).set("end", props.end)).undo_by("zoom", Value{}.set("factor", 1.0 / *factor).set("at", *at));
}

ActResult DopeSheet::fit(ActContext&) {
    double low = std::numeric_limits<double>::infinity(), high = -low;
    for (const dope::Row& row : rows_)
        for (const dope::Key& key : row.keys) low = std::min(low, key.at), high = std::max(high, key.at);
    if (low > high) low = 0, high = 1;
    const double room = std::max((high - low) * 0.08, 0.25);
    write_view(std::max(0.0, low - room), high + room);
    return ActResult::done(Value{}.set("start", props.start).set("end", props.end));
}

// ── What a reader is told ──

spec::SemanticNode DopeSheet::item_node(std::string_view path, const dope::Address& address) const {
    spec::SemanticNode item;
    const std::string where = dope::address_of(address);
    item.id = std::format("{}/{}", path, where);
    const auto row = std::ranges::find(rows_, address.row, &dope::Row::id);
    const dope::Key& key = row->keys[address.key];
    item.role = Role::slider;
    item.name = std::format("{}, key {}", row->name.empty() ? row->id : row->name, address.key + 1);
    item.description = std::format("at {}", seconds_text(key.at));
    item.value = Value{}.set("value", key.at).set("min", 0.0).set("max", std::max(range().second, key.at)).set("step", rate() > 0 ? 1 / rate() : 0.01);
    item.states.set(State::selected, std::ranges::contains(chosen_, address));
    if (props.disabled || row->locked) item.states.set(State::disabled, true);
    const Rect box = attached() ? services().bounds(this->node()) : Rect{};
    if (const auto middle = position_of(where)) item.bounds = in_window(box, {middle->x - hit_key, middle->y - hit_key, 2 * hit_key, 2 * hit_key});
    auto act = [&](std::string name, std::vector<std::pair<std::string, std::string>> args = {}) { item.actions.push_back({std::move(name), Effect::reversible, {}, {}, std::move(args)}); };
    act("select");
    // A slider's steps: a frame each way, a time set, whole frames.
    if (!props.disabled && !row->locked) {
        act("increment"), act("decrement");
        act("set_value", {{"value", "f64"}});
        act("nudge", {{"frames", "i32"}});
    }
    return item;
}

void DopeSheet::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    std::size_t keys = 0;
    for (const dope::Row& row : rows_) keys += row.keys.size();
    node.description = !problem_.empty() ? problem_ : std::format("{} rows, {} keys, {} chosen; from {} to {}", rows_.size(), keys, chosen_.size(), seconds_text(range().first), seconds_text(range().second));
    node.value = Value{}.set("rows", dope::write(rows_)).set("selected", addresses_value(chosen_));
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<spec::SemanticNode> DopeSheet::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    for (const dope::Row& row : rows_)
        for (std::size_t key = 0; key < row.keys.size(); ++key) out.push_back(item_node(path, {row.id, key}));
    return out;
}

std::optional<spec::SemanticNode> DopeSheet::virtual_item(std::string_view path, std::string_view key) const {
    const auto address = dope::parse_address(key);
    if (!address) return std::nullopt;
    const auto row = std::ranges::find(rows_, address->row, &dope::Row::id);
    if (row == rows_.end() || address->key >= row->keys.size()) return std::nullopt;
    return item_node(path, *address);
}

ActResult DopeSheet::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto address = dope::parse_address(key);
    if (!address || !virtual_item({}, key)) return ActResult::fail(std::format("there is no key `{}`", key));
    if (action == "select") return select(ctx, addresses_value(std::array{*address}));
    // A key's edit is taken back on the key, as the sheet's is: by the rows before it.
    if (action == "set_rows") return set_rows(ctx, ctx.args.get("rows") ? *ctx.args.get("rows") : ctx.args);
    // A key's own edits move it alone; the chosen keys, which the person's keys act on, stay the ones chosen.
    const auto row = std::ranges::find(rows_, address->row, &dope::Row::id);
    if (action == "set_value") {
        const Value* value = ctx.args.get("value");
        if (!value || !number_of(*value)) return ActResult::fail("`set_value` takes the key's time in seconds: {\"value\": 1.5}");
        return move_alone(*address, *number_of(*value) - row->keys[address->key].at);
    }
    if (action == "increment" || action == "decrement" || action == "nudge") {
        const Value* frames = ctx.args.get("frames");
        const Value given = action == "nudge" ? (frames ? *frames : Value(1)) : Value(action == "increment" ? 1 : -1);
        const auto count = number_of(given);
        if (!count) return ActResult::fail("`nudge` takes whole frames: {\"frames\": -1}");
        return move_alone(*address, std::round(*count) / (rate() > 0 ? rate() : 30.0));
    }
    return ActResult::fail(std::format("`{}` is no action of a key (select, increment, decrement, set_value, nudge)", action));
}

std::vector<std::string> DopeSheet::held_items() const {
    std::vector<std::string> out;
    if (drag_.editing)
        for (const dope::Address& key : chosen_) out.push_back(dope::address_of(key));
    return out;
}

void register_dope_sheet() { register_type(component_type<DopeSheet>()); }

}  // namespace omui
