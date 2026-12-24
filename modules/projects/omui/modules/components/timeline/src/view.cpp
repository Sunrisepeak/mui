module omui.ui.timeline;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import hanim.timeline;

namespace omui {

namespace {

namespace tl = hanim::timeline;

constexpr std::array<std::string_view, 4> kind_names{"video", "audio", "animation", "events"};

}  // namespace

void TimelineEditor::mounted() { read(); }

void TimelineEditor::prop_changed(TimelineEditorProp p) {
    if (p == TimelineEditorProp::document) read();
    changed();
}

void TimelineEditor::read() {
    kept_.clear(), selected_.reset(), hovered_.reset(), gesture_ = {}, last_.clear();  // the window's history may still name them: undoing those is refused
    problems_.clear();
    if (props.document.empty()) {
        model_ = {};
    } else if (auto t = tl::read_timeline(props.document, "document.timeline.xdef.json")) {
        model_ = std::move(*t);
    } else {
        model_ = {};
        for (const auto& p : t.error()) problems_.push_back(p.text());
    }
    show();
}

void TimelineEditor::show() {
    shown_ = {}, clips_.clear();
    shown_.rate = static_cast<double>(model_.rate.num) / static_cast<double>(model_.rate.den);
    for (std::size_t track = 0; track < model_.tracks.size(); ++track) {
        const tl::Track& from = model_.tracks[track];
        const std::string kind(kind_names[static_cast<std::size_t>(from.kind)]);
        shown_.rows.push_back({.id = std::to_string(track), .label = from.name, .kind = kind, .muted = from.muted});
        for (std::size_t index = 0; index < from.clips.size(); ++index) {
            const tl::Clip& clip = from.clips[index];
            lanes::Span span{.id = std::format("{}/{}", track, index), .label = clip.name, .kind = kind, .row = track,
                             .start = mlibs::time::to_seconds(clip.at), .length = mlibs::time::to_seconds(clip.length),
                             .moves = true, .begins = true, .ends = true, .stretches = false, .changes_row = true, .muted = from.muted,
                             .fade_in = mlibs::time::to_seconds(clip.fade.in), .fade_out = mlibs::time::to_seconds(clip.fade.out), .keys = {}};
            for (const tl::Property& property : clip.properties)
                for (const auto& key : property.keys.keys()) span.keys.push_back(mlibs::time::to_seconds(mlibs::time::from_seconds(key.time.count())));
            shown_.spans.push_back(std::move(span));
            clips_.emplace_back(track, index);
        }
    }
    for (const tl::Marker& marker : model_.markers) shown_.markers.push_back({.at = mlibs::time::to_seconds(marker.at), .row = std::nullopt, .name = marker.name});
    std::ranges::stable_sort(shown_.markers, {}, &lanes::Marker::at);
}

lanes::View TimelineEditor::view() const noexcept { return lanes::in_range({start_, props.zoom, mlibs::time::to_seconds(model_.rate.frame_time(props.frame))}); }

std::optional<std::size_t> TimelineEditor::span_of(std::size_t track, std::size_t clip) const noexcept {
    const auto found = std::ranges::find(clips_, std::pair{track, clip});
    return found == clips_.end() ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(found - clips_.begin()));
}

void TimelineEditor::changed() {
    if (!attached()) return;
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

Size TimelineEditor::measure(MeasureContext&, std::optional<float> width, std::optional<float> height, mlibs::layout::Available, mlibs::layout::Available) {
    const float tracks = static_cast<float>(std::max<std::size_t>(1, model_.tracks.size()));
    return {width.value_or(720), height.value_or(ruler + tracks * track_height)};
}

void TimelineEditor::set_frame(std::int64_t frame) {
    const auto f = static_cast<std::int32_t>(std::clamp<std::int64_t>(frame, 0, std::numeric_limits<std::int32_t>::max()));
    if (f == props.frame) return;
    props.frame = f;
    if (attached()) services().write_back(node(), "frame", Value(f));
    changed();
}

ActResult TimelineEditor::edit(std::expected<tl::Change, tl::EditFailure> change) {
    if (!change) return ActResult::fail(change.error().text());
    auto undo = tl::apply(model_, *change);
    if (!undo) return ActResult::fail(undo.error().text());
    gesture_ = {}, hovered_.reset();
    show();
    last_ = change->what;
    if (attached()) emit_edited(tl::write_timeline(model_), change->what);
    changed();
    // Its inverse kept here; the window's history holds the action that makes it.
    const std::int64_t id = next_++;
    kept_.emplace(id, std::move(*undo));
    return ActResult::done(Value(change->what)).undo_by("revert", Value{}.set("change", id));
}

// ── Actions ─────────────────────────────────────────────────────────────

ActResult TimelineEditor::seek(ActContext&, const Value& frame) {
    set_frame(frame.as_int(0));
    return ActResult::done(Value(props.frame));
}

ActResult TimelineEditor::select(ActContext&, const SelectArgs& args) {
    const std::int64_t track = args.track.as_int(-1), clip = args.clip.as_int(-1);
    if (track < 0) {
        selected_.reset();
    } else {
        if (static_cast<std::size_t>(track) >= model_.tracks.size() || clip < 0 || static_cast<std::size_t>(clip) >= model_.tracks[static_cast<std::size_t>(track)].clips.size())
            return ActResult::fail(std::format("there is no clip {} on track {}", clip, track));
        selected_ = {static_cast<std::size_t>(track), static_cast<std::size_t>(clip)};
    }
    if (attached()) emit_selected(static_cast<std::int32_t>(clip), static_cast<std::int32_t>(track));
    changed();
    return ActResult::done();
}

ActResult TimelineEditor::move(ActContext&, const MoveArgs& args) {
    const auto track = static_cast<std::size_t>(std::max<std::int64_t>(0, args.track.as_int(0)));
    const auto clip = static_cast<std::size_t>(std::max<std::int64_t>(0, args.clip.as_int(0)));
    const auto to = static_cast<std::size_t>(std::max<std::int64_t>(0, args.to_track.as_int(static_cast<std::int64_t>(track))));
    ActResult r = edit(tl::move(model_, track, clip, to, model_.rate.frame_time(args.frame.as_int(0))));
    if (r.ok) {
        // The moved clip stays selected where it landed.
        const mlibs::time::Flicks at = model_.rate.frame_time(args.frame.as_int(0));
        const auto& clips = model_.tracks[to].clips;
        const auto it = std::ranges::find(clips, at, &tl::Clip::at);
        if (it != clips.end()) selected_ = {to, static_cast<std::size_t>(it - clips.begin())};
    }
    return r;
}

ActResult TimelineEditor::trim(ActContext&, const TrimArgs& args) {
    return edit(tl::trim(model_, static_cast<std::size_t>(std::max<std::int64_t>(0, args.track.as_int(0))), static_cast<std::size_t>(std::max<std::int64_t>(0, args.clip.as_int(0))),
                         model_.rate.frame_time(args.frame.as_int(0)), model_.rate.frame_time(args.frames.as_int(0))));
}

ActResult TimelineEditor::split(ActContext&) {
    if (!selected_) return ActResult::fail("no clip is selected");
    return edit(tl::split(model_, selected_->first, selected_->second, model_.rate.frame_time(props.frame)));
}

ActResult TimelineEditor::remove(ActContext&, const Value& ripple) {
    if (!selected_) return ActResult::fail("no clip is selected");
    const auto [track, clip] = *selected_;
    ActResult r = edit(ripple.as_bool(false) ? tl::ripple_remove(model_, track, clip) : tl::remove(model_, track, clip));
    if (r.ok) selected_.reset();
    return r;
}

ActResult TimelineEditor::revert(ActContext&, const Value& change) {
    const auto it = kept_.find(change.as_int(0));
    if (it == kept_.end()) return ActResult::fail("that change is no longer kept (the document was read again)");
    tl::Change c = std::move(it->second);
    kept_.erase(it);
    selected_.reset();
    return edit(std::move(c));
}

// ── Pointer and keys ────────────────────────────────────────────────────

bool TimelineEditor::on_event(EventContext& ctx, const InputEvent& e) {
    if (const auto* k = std::get_if<KeyEvent>(&e); k && k->kind == KeyKind::down) {
        const std::int64_t step = k->mods.has(Modifier::shift) ? model_.rate.num / std::max<std::int64_t>(1, model_.rate.den) : 1;  // a second with Shift
        if (k->key == Key::left) set_frame(props.frame - step);
        else if (k->key == Key::right) set_frame(props.frame + step);
        else if (k->key == Key::home) set_frame(0);
        else if (k->key == Key::end) set_frame(model_.rate.frame_at(model_.duration()));
        else if (k->key == Key::delete_ || k->key == Key::backspace) {
            (void)services().perform(node(), "remove", Value{}.set("ripple", k->mods.has(Modifier::shift)));  // as the person: into the history
        } else {
            return false;
        }
        ctx.handled = true;
        return true;
    }
    if (const auto* wheel = std::get_if<WheelEvent>(&e)) {
        lanes::View seen = view();
        if (!lanes::wheel(seen, *wheel, ctx.local)) return false;
        if (seen.zoom != props.zoom) {
            props.zoom = seen.zoom;
            if (attached()) services().write_back(node(), "zoom", Value(seen.zoom));
        }
        start_ = seen.start;
        changed();
        ctx.handled = true;
        return true;
    }
    const auto* p = std::get_if<PointerEvent>(&e);
    if (!p) return false;
    if (p->kind == PointerKind::leave || (p->kind == PointerKind::move && gesture_.grip == lanes::Grip::none)) {
        const auto found = p->kind == PointerKind::leave ? std::nullopt : lanes::span_at(shown_, view(), ctx.local);
        if (found != hovered_) {
            hovered_ = found;
            ctx.repaint();
        }
        return false;
    }
    if (p->kind == PointerKind::down) services().focus(node());
    std::vector<std::size_t> chosen;
    if (selected_)
        if (const auto span = span_of(selected_->first, selected_->second)) chosen.push_back(*span);
    const lanes::Done done = lanes::pointer(shown_, view(), gesture_, chosen, *p, ctx.local, false);
    if (!done.consumed) return false;
    if (done.capture) services().capture_pointer(node());
    if (done.release) services().release_pointer();
    if (done.sought) set_frame(static_cast<std::int64_t>(std::llround(*done.sought * shown_.rate)));
    if (done.selected) {
        if (done.selected->empty()) selected_.reset();
        else selected_ = clips_[done.selected->front()];
        if (attached()) emit_selected(selected_ ? static_cast<std::int32_t>(selected_->second) : -1, selected_ ? static_cast<std::int32_t>(selected_->first) : -1);
    }
    if (const auto& made = done.committed) {
        // The gesture's edit made as the person's action, so it joins the history (S-12) as a key's or an agent's would.
        const auto [from, index] = clips_[made->span];
        const tl::Clip& c = model_.tracks[from].clips[index];
        const auto frame = [&](mlibs::time::Flicks t) { return static_cast<std::int64_t>(model_.rate.frame_at(t)); };
        const auto track = static_cast<std::int64_t>(from), clip = static_cast<std::int64_t>(index);
        const std::int64_t by = std::llround(made->shift * shown_.rate);
        const mlibs::time::Flicks shift = by >= 0 ? model_.rate.frame_time(by) : -model_.rate.frame_time(-by);
        if (made->grip == lanes::Grip::whole)
            (void)services().perform(node(), "move", Value{}.set("track", track).set("clip", clip).set("to_track", static_cast<std::int64_t>(made->to_row)).set("frame", frame(c.at + shift)));
        else if (made->grip == lanes::Grip::begin)
            (void)services().perform(node(), "trim", Value{}.set("track", track).set("clip", clip).set("frame", frame(c.at + shift)).set("frames", frame(c.length - shift)));
        else
            (void)services().perform(node(), "trim", Value{}.set("track", track).set("clip", clip).set("frame", frame(c.at)).set("frames", frame(c.length + shift)));
    }
    if (done.repaint) changed();
    ctx.handled = true;
    return true;
}

// ── The picture ─────────────────────────────────────────────────────────

void TimelineEditor::paint(PaintContext& ctx) const {
    ctx.list.fill_rect({0, 0, ctx.size.width, ctx.size.height}, ctx.theme.color("surface"));
    if (!problems_.empty()) {  // a document that does not read: its first problem, in red, where the tracks would be
        if (notice_.empty()) notice_.emplace_back();
        notice_[0].set_text(problems_.front());
        notice_[0].paint(ctx, {8, ruler + 8}, ctx.theme.color("danger"));
        return;
    }
    std::vector<std::size_t> chosen;
    if (selected_)
        if (const auto span = span_of(selected_->first, selected_->second)) chosen.push_back(*span);
    lanes::paint(ctx, shown_, view(), gesture_, chosen, hovered_, labels_);
}

void TimelineEditor::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    node.name = model_.name;
    Value v;
    const mlibs::time::Rate rate = model_.rate;
    v.set("frame", props.frame).set("rate", std::format("{}/{}", rate.num, rate.den)).set("frames", rate.frame_at(model_.duration()));
    if (selected_) v.set("selected", Value{}.set("track", static_cast<std::int64_t>(selected_->first)).set("clip", static_cast<std::int64_t>(selected_->second)));
    if (!last_.empty()) v.set("last", last_);
    Value::List tracks;
    for (const tl::Track& track : model_.tracks) {
        Value::List clips;
        for (const tl::Clip& c : track.clips)
            clips.push_back(Value{}.set("name", c.name).set("source", c.source).set("frame", rate.frame_at(c.at)).set("frames", rate.frame_at(c.length)));
        tracks.push_back(Value{}.set("name", track.name).set("kind", std::string(kind_names[static_cast<std::size_t>(track.kind)])).set("clips", Value(std::move(clips))));
    }
    v.set("tracks", Value(std::move(tracks)));
    if (!problems_.empty()) v.set("problems", Value(Value::List(problems_.begin(), problems_.end())));
    node.value = std::move(v);
}

}  // namespace omui
