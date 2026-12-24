// omui.ui.timeline:clips (clips.cppm): the data read, a person's pointer and keys, an agent's actions, and what a
// reader is told.
module omui.ui.timeline;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {

namespace {

[[nodiscard]] std::optional<double> number_of(const Value& value) {
    if (!value.is_number() || !std::isfinite(value.as_double())) return std::nullopt;
    return value.as_double();
}
[[nodiscard]] std::string text_of(const Value& item, std::string_view key) {
    const Value* found = item.get(key);
    return found && found->type() == Value::Type::text ? std::string(found->as_string()) : std::string();
}
[[nodiscard]] bool flag_of(const Value& item, std::string_view key) {
    const Value* found = item.get(key);
    return found && found->as_bool(false);
}
[[nodiscard]] std::optional<double> member_of(const Value& item, std::string_view key) {
    const Value* found = item.get(key);
    return found ? number_of(*found) : std::nullopt;
}
[[nodiscard]] std::string seconds_text(double seconds) { return std::format("{:.3f} s", seconds); }
// A span's id as a key of the semantic tree, which `/` parts.
[[nodiscard]] std::string key_of(std::string_view id) {
    std::string key(id);
    std::ranges::replace(key, '/', ':');
    return key;
}

}  // namespace

void Tracks::mounted() { read(); }

void Tracks::prop_changed(TracksProp p) {
    if (p == TracksProp::rows || p == TracksProp::spans || p == TracksProp::markers || p == TracksProp::rate || p == TracksProp::row_height) read();
    // Others move while a hand drags: the drag goes on.
    if (p == TracksProp::others) read_others();
    if (p == TracksProp::selected) {
        chosen_.clear();
        if (const Value::List* ids = props.selected.list())
            for (const Value& id : *ids)
                if (const auto span = span_named(id.as_string())) chosen_.push_back(*span);
    }
    changed();
}

void Tracks::read() {
    // A drag under way is over another picture once the data are others: it is dropped, its pointer let go.
    if (gesture_.grip != lanes::Grip::none && attached()) services().release_pointer();
    gesture_ = {}, hovered_.reset(), problem_.clear();
    model_ = {}, allowed_.clear(), chosen_.clear();
    model_.rate = props.rate >= 1 && std::isfinite(props.rate) ? std::min(props.rate, lanes::rate_most) : 30;
    model_.row_height = static_cast<float>(std::clamp(props.row_height, 16.0, 200.0));
    const auto wrong = [this](std::string_view list, std::size_t index, std::string_view what) {
        if (problem_.empty()) problem_ = std::format("{}[{}]: {}", list, index, what);
    };
    std::map<std::string, std::size_t, std::less<>> rows, spans;
    if (const Value::List* list = props.rows.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const Value& item = (*list)[index];
            const std::string id = text_of(item, "id");
            if (id.empty() || rows.contains(id)) {
                wrong("rows", index, id.empty() ? "a row has an `id`" : "its `id` is another row's");
                continue;
            }
            rows.emplace(id, model_.rows.size());
            const std::string label = text_of(item, "label");
            model_.rows.push_back({.id = id, .label = label.empty() ? id : label, .kind = text_of(item, "kind"), .muted = flag_of(item, "muted"), .icon = text_of(item, "icon")});
        }
    if (const Value::List* list = props.spans.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const Value& item = (*list)[index];
            lanes::Span span;
            span.id = text_of(item, "id");
            const auto start = member_of(item, "start"), end = member_of(item, "end");
            if (span.id.empty() || spans.contains(span.id) || !start || !end || *end < *start) {
                wrong("spans", index, span.id.empty() ? "a span has an `id`" : spans.contains(span.id) ? "its `id` is another span's" : "a span runs from `start` to `end`, in seconds");
                continue;
            }
            span.start = *start, span.length = *end - *start;
            const std::string label = text_of(item, "label");
            span.label = label.empty() ? span.id : label;
            span.kind = text_of(item, "kind");
            const std::string row = text_of(item, "row");
            if (const auto found = rows.find(row); !row.empty() && found != rows.end()) {
                span.row = found->second;
            } else {
                if (!row.empty()) wrong("spans", index, std::format("no row `{}`", row));
                span.row = model_.rows.size();  // one of its own
                model_.rows.push_back({.id = span.id, .label = span.label, .kind = span.kind, .muted = false, .icon = {}});
            }
            const bool editable = !props.disabled;
            span.moves = editable && flag_of(item, "moves");
            span.begins = editable && flag_of(item, "begins");
            span.ends = editable && flag_of(item, "ends");
            span.stretches = editable && flag_of(item, "stretches");
            span.changes_row = editable && flag_of(item, "changes_row");
            span.muted = flag_of(item, "muted");
            span.fade_in = member_of(item, "fade_in").value_or(0), span.fade_out = member_of(item, "fade_out").value_or(0);
            if (const Value* keys = item.get("keys"); keys && keys->list())
                for (const Value& key : *keys->list())
                    if (const auto at = number_of(key)) span.keys.push_back(*at);
            allowed_.push_back({.splits = editable && flag_of(item, "splits"), .removes = editable && flag_of(item, "removes"), .closes = editable && flag_of(item, "closes")});
            spans.emplace(span.id, model_.spans.size());
            model_.spans.push_back(std::move(span));
        }
    if (const Value::List* list = props.markers.list())
        for (std::size_t index = 0; index < list->size(); ++index) {
            const Value& item = (*list)[index];
            const auto at = member_of(item, "at");
            if (!at) {
                wrong("markers", index, "a marker is `at` a moment, in seconds");
                continue;
            }
            lanes::Marker marker{.at = *at, .row = std::nullopt, .name = text_of(item, "name")};
            if (const auto found = rows.find(text_of(item, "row")); found != rows.end()) marker.row = found->second;
            model_.markers.push_back(std::move(marker));
        }
    std::ranges::stable_sort(model_.markers, {}, &lanes::Marker::at);
    read_others();
    if (const Value::List* ids = props.selected.list())
        for (const Value& id : *ids)
            if (const auto found = spans.find(id.as_string()); found != spans.end()) chosen_.push_back(found->second);
}

void Tracks::read_others() {
    model_.others.clear();
    const Value::List* list = props.others.list();
    if (!list) return;
    for (const Value& item : *list) {
        lanes::Other other{.who = text_of(item, "who"), .hue = static_cast<std::size_t>(std::max(0.0, member_of(item, "hue").value_or(0))), .span = std::nullopt, .row = std::nullopt,
                           .from = member_of(item, "from").value_or(0), .to = member_of(item, "to").value_or(0), .holds = flag_of(item, "holds")};
        const std::string span = text_of(item, "span"), row = text_of(item, "row");
        if (const auto found = span_named(span); !span.empty() && found) other.span = *found;
        else if (const auto at = std::ranges::find(model_.rows, row, &lanes::Row::id); !row.empty() && at != model_.rows.end())
            other.row = static_cast<std::size_t>(at - model_.rows.begin());
        if (other.span || other.row) model_.others.push_back(std::move(other));
    }
}

void Tracks::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size Tracks::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    const float rows = static_cast<float>(std::max<std::size_t>(1, model_.rows.size()));
    size_ = {width.value_or(720), height.value_or(lanes::ruler + rows * model_.row_height)};
    return size_;
}

void Tracks::paint(PaintContext& ctx) const {
    size_ = ctx.size;
    ctx.list.fill_rect({0, 0, ctx.size.width, ctx.size.height}, ctx.theme.color("surface"));
    lanes::paint(ctx, model_, view(), gesture_, chosen_, hovered_, labels_);
    if (!problem_.empty()) {
        parts::Label one;
        one.set_style("caption");
        one.set_text(problem_);
        one.paint(ctx, {lanes::header + 8, ctx.size.height - 20}, ctx.theme.color("danger"));
    }
}

std::optional<std::size_t> Tracks::span_named(std::string_view id) const noexcept {
    const auto found = std::ranges::find(model_.spans, id, &lanes::Span::id);
    return found == model_.spans.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - model_.spans.begin()));
}

std::optional<std::size_t> Tracks::span_keyed(std::string_view key) const noexcept {
    for (std::size_t index = 0; index < model_.spans.size(); ++index)
        if (key_of(model_.spans[index].id) == key) return index;
    return std::nullopt;
}

std::optional<Rect> Tracks::box_of(std::string_view id) const {
    const auto found = span_named(id);
    if (!found) return std::nullopt;
    const lanes::Span& span = model_.spans[*found];
    return lanes::box_in(model_, view(), {.start = span.start, .length = span.length, .row = span.row});
}

Value Tracks::ids_of(std::span<const std::size_t> spans) const {
    Value::List out;
    for (const std::size_t span : spans) out.emplace_back(model_.spans[span].id);
    return Value(std::move(out));
}

void Tracks::choose(std::vector<std::size_t> spans) {
    if (spans == chosen_) return;
    chosen_ = std::move(spans);
    const Value ids = ids_of(chosen_);
    write_selected(ids);
    if (attached()) emit_selected(ids);
    changed();
}

void Tracks::seek(double time) {
    time = std::max(0.0, time);
    if (time == props.time) return;
    write_time(time);
    if (attached()) emit_sought(time);
    changed();
}

lanes::View Tracks::whole() const noexcept {
    double low = std::numeric_limits<double>::infinity(), high = -low;
    for (const lanes::Span& span : model_.spans) low = std::min(low, span.start), high = std::max(high, span.start + span.length);
    if (!model_.markers.empty()) low = std::min(low, model_.markers.front().at), high = std::max(high, model_.markers.back().at);
    if (low > high) low = 0, high = 1;
    const double room = std::max((high - low) * 0.04, 0.1);
    const double start = std::max(0.0, low - room);
    return lanes::in_range({start, static_cast<double>(std::max(size_.width - lanes::header, 1.0f)) / std::max(high + room - start, 0.1), props.time});
}

lanes::View Tracks::view() const noexcept { return props.zoom == 0 ? whole() : lanes::in_range({props.start, props.zoom, props.time}); }

void Tracks::write_view(double start, double zoom) {
    write_start(std::max(0.0, start));
    write_zoom(std::clamp(zoom, lanes::zoom_least, lanes::zoom_most));
    changed();
}

ActResult Tracks::tell_moved(const lanes::Gesture& done) {
    Value::List items;
    for (const std::size_t index : done.spans) {
        const lanes::Placed where = lanes::placed(model_, done, index);
        items.push_back(Value{}.set("id", model_.spans[index].id).set("start", where.start).set("row", model_.rows[where.row].id));
    }
    const Value told{std::move(items)};
    if (attached()) emit_moved(told);
    return ActResult::done(told);
}

ActResult Tracks::tell_edge(lanes::Grip grip, bool stretch, std::size_t index, double time) {
    const std::string& id = model_.spans[index].id;
    if (attached()) {
        if (grip == lanes::Grip::begin) emit_begun(id, time);
        else if (stretch) emit_stretched(id, time);
        else emit_ended(id, time);
    }
    return ActResult::done(Value{}.set("id", id).set("time", time));
}

// ── A person's pointer and keys ──

bool Tracks::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* key = std::get_if<KeyEvent>(&e); key && key->kind == KeyKind::down) {
        if (key->mods.has(Modifier::ctrl) || key->mods.has(Modifier::alt) || key->mods.has(Modifier::meta)) return false;
        const bool shift = key->mods.has(Modifier::shift);
        const double frame = 1 / model_.rate;
        if (key->key == omui::Key::left || key->key == omui::Key::right) {
            const int frames = (key->key == omui::Key::left ? -1 : 1) * (shift ? 10 : 1);
            if (chosen_.empty()) seek(lanes::to_frame(model_, props.time + frames * frame));
            else (void)services().perform(node(), "nudge", Value{}.set("frames", frames));  // as the person
        } else if (key->key == omui::Key::home) {
            seek(0);
        } else if (key->key == omui::Key::end) {
            double end = 0;
            for (const lanes::Span& span : model_.spans) end = std::max(end, span.start + span.length);
            seek(lanes::to_frame(model_, end));
        } else if ((key->key == omui::Key::delete_ || key->key == omui::Key::backspace) && !chosen_.empty()) {
            (void)services().perform(node(), "remove_spans", Value{}.set("close", shift));
        } else if (key->key == omui::Key::s && !shift && !chosen_.empty()) {
            (void)services().perform(node(), "split_spans", Value{}.set("time", props.time));
        } else if (key->key == omui::Key::escape && !chosen_.empty()) {
            (void)services().perform(node(), "select", Value{}.set("items", Value(Value::List{})));
        } else {
            return false;
        }
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        lanes::View seen = view();
        if (!lanes::wheel(seen, *wheel, ctx.local)) return false;
        write_view(seen.start, seen.zoom);
        ctx.handled = true;
        return true;
    }
    const auto* event = std::get_if<PointerEvent>(&e);
    if (!event) return false;
    if (event->kind == PointerKind::leave || (event->kind == PointerKind::move && gesture_.grip == lanes::Grip::none)) {
        const auto found = event->kind == PointerKind::leave ? std::nullopt : lanes::span_at(model_, view(), ctx.local);
        if (found != hovered_) {
            hovered_ = found;
            emit_hovered(found ? model_.spans[*found].id : std::string());
            ctx.repaint();
        }
        return false;
    }
    if (event->kind == PointerKind::down) {
        services().focus(node());
        if (props.zoom == 0) write_view(view().start, view().zoom);  // taken hold of: what is dragged does not change it
    }
    const lanes::Done done = lanes::pointer(model_, view(), gesture_, chosen_, *event, ctx.local, true);
    if (!done.consumed) return false;
    if (done.capture) services().capture_pointer(node());
    if (done.release) services().release_pointer();
    if (done.sought) seek(*done.sought);
    if (done.selected) choose(*done.selected);
    const bool dragging = gesture_.grip == lanes::Grip::whole || gesture_.grip == lanes::Grip::begin || gesture_.grip == lanes::Grip::end;
    if (event->kind == PointerKind::move && dragging && gesture_.moved && attached())
        emit_changing(model_.spans[gesture_.span].id, gesture_.grip == lanes::Grip::whole ? "moved" : gesture_.grip == lanes::Grip::begin ? "begun" : gesture_.stretch ? "stretched" : "ended");
    if (const auto& made = done.committed) {
        // The gesture's end made as the person's action, as a key's or an agent's is.
        const lanes::Placed where = lanes::placed(model_, *made, made->span);
        const std::string& id = model_.spans[made->span].id;
        if (made->grip == lanes::Grip::whole) {
            const std::string row = where.row == model_.spans[made->span].row ? std::string() : model_.rows[where.row].id;
            const Value before = ids_of(chosen_);
            chosen_ = made->spans;
            (void)services().perform(node(), "move_spans", Value{}.set("by", made->shift).set("row", row));
            if (ids_of(chosen_) != before) write_selected(ids_of(chosen_));
        } else {
            const std::string_view action = made->grip == lanes::Grip::begin ? "begin_span" : made->stretch ? "stretch_span" : "end_span";
            (void)services().perform(node(), action, Value{}.set("id", id).set("time", made->grip == lanes::Grip::begin ? where.start : where.start + where.length));
        }
    }
    if (done.repaint) changed();
    ctx.handled = true;
    return true;
}

// ── An agent's actions (each a person's gesture too) ──

ActResult Tracks::select(ActContext&, const Value& items) {
    if (!items.is_null() && !items.list()) return ActResult::fail("`select` takes a list of spans' ids: {\"items\": [\"a\"]}");
    std::vector<std::size_t> spans;
    if (const Value::List* list = items.list())
        for (const Value& id : *list) {
            const auto found = span_named(id.as_string());
            if (!found) return ActResult::fail(std::format("there is no span `{}`", id.as_string()));
            spans.push_back(*found);
        }
    const Value before = ids_of(chosen_);
    choose(std::move(spans));
    return ActResult::done(ids_of(chosen_)).undo_by("select", Value{}.set("items", before));
}

ActResult Tracks::move_spans(ActContext&, const MoveSpansArgs& args) {
    const auto by = number_of(args.by);
    const std::string row = args.row.type() == Value::Type::text ? std::string(args.row.as_string()) : std::string();
    if (!by) return ActResult::fail("`move_spans` takes how far in seconds: {\"by\": 0.5, \"row\": \"\"}");
    return move(chosen_, *by, row);
}

ActResult Tracks::move(std::span<const std::size_t> spans, double by, const std::string& row) {
    lanes::Gesture made;
    made.grip = lanes::Grip::whole;
    for (const std::size_t span : spans)
        if (model_.spans[span].moves) made.spans.push_back(span);
    if (made.spans.empty()) return ActResult::fail("no chosen span can be moved: `select` one that `moves`");
    made.span = made.spans.front();
    made.to_row = model_.spans[made.span].row;
    double earliest = model_.spans[made.span].start;
    for (const std::size_t span : made.spans) earliest = std::min(earliest, model_.spans[span].start);
    made.shift = std::max(by, -earliest);
    if (!row.empty()) {
        const auto found = std::ranges::find(model_.rows, row, &lanes::Row::id);
        if (found == model_.rows.end()) return ActResult::fail(std::format("there is no row `{}`", row));
        if (made.spans.size() != 1 || !model_.spans[made.span].changes_row) return ActResult::fail("one span that may change its row goes to another at a time");
        if (found->kind != model_.rows[made.to_row].kind) return ActResult::fail(std::format("`{}` is a row of another kind", row));
        made.to_row = static_cast<std::size_t>(found - model_.rows.begin());
    }
    return tell_moved(made);
}

ActResult Tracks::nudge(ActContext& ctx, const Value& frames) {
    const auto count = number_of(frames);
    if (!count) return ActResult::fail("`nudge` takes whole frames: {\"frames\": -1}");
    return move_spans(ctx, MoveSpansArgs{.by = Value(std::round(*count) / model_.rate), .row = Value(std::string())});
}

ActResult Tracks::begin_span(ActContext&, const BeginSpanArgs& args) {
    const auto found = span_named(args.id.as_string());
    const auto time = number_of(args.time);
    if (!found || !time) return ActResult::fail("`begin_span` takes a span's id and a time: {\"id\": \"a\", \"time\": 1}");
    const lanes::Span& span = model_.spans[*found];
    if (!span.begins) return ActResult::fail(std::format("the beginning of `{}` is not dragged", span.id));
    if (*time < 0 || *time >= span.start + span.length) return ActResult::fail(std::format("`{}` ends at {}: it begins before that, 0 or later", span.id, seconds_text(span.start + span.length)));
    return tell_edge(lanes::Grip::begin, false, *found, *time);
}

ActResult Tracks::end_span(ActContext&, const EndSpanArgs& args) {
    const auto found = span_named(args.id.as_string());
    const auto time = number_of(args.time);
    if (!found || !time) return ActResult::fail("`end_span` takes a span's id and a time: {\"id\": \"a\", \"time\": 2}");
    const lanes::Span& span = model_.spans[*found];
    if (!span.ends) return ActResult::fail(std::format("the end of `{}` is not dragged", span.id));
    if (*time <= span.start) return ActResult::fail(std::format("`{}` begins at {}: it ends after that", span.id, seconds_text(span.start)));
    return tell_edge(lanes::Grip::end, false, *found, *time);
}

ActResult Tracks::stretch_span(ActContext&, const StretchSpanArgs& args) {
    const auto found = span_named(args.id.as_string());
    const auto time = number_of(args.time);
    if (!found || !time) return ActResult::fail("`stretch_span` takes a span's id and a time: {\"id\": \"a\", \"time\": 2}");
    const lanes::Span& span = model_.spans[*found];
    if (!span.stretches) return ActResult::fail(std::format("`{}` is not stretched", span.id));
    if (*time <= span.start) return ActResult::fail(std::format("`{}` begins at {}: it ends after that", span.id, seconds_text(span.start)));
    return tell_edge(lanes::Grip::end, true, *found, *time);
}

ActResult Tracks::split_spans(ActContext&, const Value& time) {
    const auto given = number_of(time);
    if (!given) return ActResult::fail("`split_spans` takes a time in seconds: {\"time\": 1.5}");
    return cut(chosen_, *given);
}

ActResult Tracks::cut(std::span<const std::size_t> spans, double at) {
    Value::List cut;
    for (const std::size_t index : spans) {
        const lanes::Span& span = model_.spans[index];
        if (!allowed_[index].splits || at <= span.start || at >= span.start + span.length) continue;
        cut.emplace_back(span.id);
    }
    if (cut.empty()) return ActResult::fail(std::format("no chosen span can be cut at {}: `select` one that crosses it and `splits`", seconds_text(at)));
    if (attached())
        emit_split(Value(cut), at);
    return ActResult::done(Value(std::move(cut)));
}

ActResult Tracks::remove_spans(ActContext&, const Value& close) { return take(chosen_, close.as_bool(false)); }

ActResult Tracks::take(std::span<const std::size_t> spans, bool closing) {
    Value::List gone;
    for (const std::size_t index : spans)
        if (closing ? allowed_[index].closes : allowed_[index].removes) gone.emplace_back(model_.spans[index].id);
    if (gone.empty()) return ActResult::fail(closing ? "no chosen span can be taken out with its gap: `select` one that `closes`" : "no chosen span can be taken out: `select` one that `removes`");
    const Value told{std::move(gone)};
    if (attached()) emit_removed(closing, told);
    return ActResult::done(told);
}

ActResult Tracks::seek_to(ActContext&, const Value& time) {
    const auto at = number_of(time);
    if (!at || *at < 0) return ActResult::fail("`seek_to` takes a time in seconds, 0 or more: {\"time\": 2}");
    const double before = props.time;
    seek(*at);
    return ActResult::done(Value(props.time)).undo_by("seek_to", Value{}.set("time", before));
}

ActResult Tracks::scale_view(ActContext&, const ScaleViewArgs& args) {
    const auto factor = number_of(args.factor), about = number_of(args.about);
    if (!factor || *factor <= 0 || !about) return ActResult::fail("`scale_view` takes a factor above 0 and a time: {\"factor\": 2, \"about\": 1}");
    const lanes::View now = view();
    const double before = now.zoom;
    const double zoom = std::clamp(now.zoom * *factor, lanes::zoom_least, lanes::zoom_most);
    write_view(*about - (*about - now.start) * now.zoom / zoom, zoom);
    return ActResult::done(Value{}.set("start", props.start).set("zoom", props.zoom)).undo_by("scale_view", Value{}.set("factor", before / props.zoom).set("about", *about));
}

ActResult Tracks::fit_view(ActContext&) {
    const lanes::View all = whole();
    write_view(all.start, all.zoom);
    return ActResult::done(Value{}.set("start", props.start).set("zoom", props.zoom));
}

// ── What a reader is told ──

spec::SemanticNode Tracks::item_node(std::string_view path, std::size_t index) const {
    const lanes::Span& span = model_.spans[index];
    spec::SemanticNode item;
    item.id = std::format("{}/{}", path, key_of(span.id));
    item.role = Role::slider;
    item.name = span.label;
    item.description = std::format("on {}, from {} to {}", model_.rows[span.row].label, seconds_text(span.start), seconds_text(span.start + span.length));
    item.value = Value{}.set("value", span.start).set("min", 0.0).set("max", std::max(span.start, props.time)).set("step", 1 / model_.rate).set("start", span.start).set("end", span.start + span.length);
    item.states.set(State::selected, std::ranges::contains(chosen_, index));
    const Rect box = attached() ? services().bounds(this->node()) : Rect{};
    if (const auto part = box_of(span.id)) item.bounds = spec::Rect{box.x + part->x, box.y + part->y, part->width, part->height};
    const auto act = [&](std::string name, std::vector<std::pair<std::string, std::string>> args = {}) { item.actions.push_back({std::move(name), Effect::reversible, {}, {}, std::move(args)}); };
    act("select");
    if (span.moves) act("increment"), act("decrement"), act("set_value", {{"value", "f64"}}), act("nudge", {{"frames", "i32"}});
    if (span.begins) act("begin_span", {{"time", "f64"}});
    if (span.ends) act("end_span", {{"time", "f64"}});
    if (span.stretches) act("stretch_span", {{"time", "f64"}});
    if (allowed_[index].splits) act("split_spans", {{"time", "f64"}});
    if (allowed_[index].removes) act("remove_spans");
    return item;
}

void Tracks::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.description = !problem_.empty()
                           ? problem_
                           : std::format("{} rows, {} spans, {} markers, {} chosen; the playhead at {}", model_.rows.size(), model_.spans.size(), model_.markers.size(), chosen_.size(), seconds_text(props.time));
    Value::List rows;
    for (const lanes::Row& row : model_.rows) rows.push_back(Value{}.set("id", row.id).set("label", row.label));
    node.value = Value{}.set("rows", Value(std::move(rows))).set("selected", ids_of(chosen_)).set("time", props.time).set("start", view().start).set("zoom", view().zoom);
    if (props.disabled) node.states.set(State::disabled, true);
}

std::vector<spec::SemanticNode> Tracks::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    out.reserve(model_.spans.size());
    for (std::size_t index = 0; index < model_.spans.size(); ++index) out.push_back(item_node(path, index));
    return out;
}

std::optional<spec::SemanticNode> Tracks::virtual_item(std::string_view path, std::string_view key) const {
    const auto found = span_keyed(key);
    if (!found) return std::nullopt;
    return item_node(path, *found);
}

ActResult Tracks::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const auto found = span_keyed(key);
    if (!found) return ActResult::fail(std::format("there is no span `{}`", key));
    const std::string id = model_.spans[*found].id;
    if (action == "select") return select(ctx, Value(Value::List{Value(id)}));
    // What is done to one span is done to it alone; the spans chosen, which the person's keys act on, stay theirs.
    const std::array<std::size_t, 1> alone{*found};
    const lanes::Span& span = model_.spans[*found];
    const Value* given = ctx.args.get("time");
    const Value time = given ? *given : Value{};
    if (action == "increment" || action == "decrement" || action == "nudge" || action == "set_value") {
        if (!span.moves) return ActResult::fail(std::format("`{}` is not moved", span.id));
        if (action == "set_value") {
            const Value* value = ctx.args.get("value");
            if (!value || !number_of(*value)) return ActResult::fail("`set_value` takes the span's start in seconds: {\"value\": 1.5}");
            return move(alone, *number_of(*value) - span.start, {});
        }
        const Value* frames = ctx.args.get("frames");
        const auto count = number_of(action == "nudge" ? (frames ? *frames : Value(1)) : Value(action == "increment" ? 1 : -1));
        if (!count) return ActResult::fail("`nudge` takes whole frames: {\"frames\": -1}");
        return move(alone, std::round(*count) / model_.rate, {});
    }
    if (action == "begin_span") return begin_span(ctx, BeginSpanArgs{.id = Value(id), .time = time});
    if (action == "end_span") return end_span(ctx, EndSpanArgs{.id = Value(id), .time = time});
    if (action == "stretch_span") return stretch_span(ctx, StretchSpanArgs{.id = Value(id), .time = time});
    if (action == "split_spans") {
        const auto at = number_of(time);
        if (!at) return ActResult::fail("`split_spans` takes a time in seconds: {\"time\": 1.5}");
        return cut(alone, *at);
    }
    if (action == "remove_spans") {
        const Value* close = ctx.args.get("close");
        return take(alone, close && close->as_bool(false));
    }
    return ActResult::fail(std::format("`{}` is no action of a span", action));
}

std::vector<std::string> Tracks::held_items() const {
    std::vector<std::string> out;
    if (gesture_.grip == lanes::Grip::none || gesture_.grip == lanes::Grip::playhead || gesture_.grip == lanes::Grip::box) return out;
    const auto held = [&](std::size_t span) {
        if (span < model_.spans.size()) out.push_back(key_of(model_.spans[span].id));
    };
    if (gesture_.spans.empty()) held(gesture_.span);
    else
        for (const std::size_t span : gesture_.spans) held(span);
    return out;
}

void register_tracks() { register_type(component_type<Tracks>()); }

}  // namespace omui
