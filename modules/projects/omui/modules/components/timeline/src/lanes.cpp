// omui.ui.timeline:lanes (lanes.cppm): the geometry, the hand and the picture.
module omui.ui.timeline;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui::lanes {

namespace {

constexpr float marks_apart = 4;  // markers nearer than this are drawn as density

// A span's colour by what it carries.
Color kind_colour(const Theme& theme, std::string_view kind) {
    if (kind == "video") return theme.color("accent");
    if (kind == "audio") return theme.color("success");
    if (kind == "animation") return theme.color("warning");
    if (kind == "events") return theme.color("accent_pressed");
    return theme.color("text_muted");
}

double rate_of(const Model& model) noexcept { return model.rate >= 1 ? model.rate : 30; }

}  // namespace

View in_range(View view) noexcept {
    const auto time = [](double given) { return std::isfinite(given) ? std::clamp(given, 0.0, time_most) : 0.0; };
    return {time(view.start), std::isfinite(view.zoom) && view.zoom > 0 ? std::clamp(view.zoom, zoom_least, zoom_most) : View{}.zoom, time(view.time)};
}

float x_of(const View& view, double seconds) noexcept { return header + static_cast<float>((seconds - view.start) * view.zoom); }
double time_at(const View& view, float x) noexcept { return static_cast<double>(x - header) / std::max(1e-6, view.zoom) + view.start; }
double to_frame(const Model& model, double seconds) noexcept { return std::round(seconds * rate_of(model)) / rate_of(model); }

std::optional<std::size_t> row_at(const Model& model, float y) noexcept {
    if (y < ruler) return std::nullopt;
    const auto index = static_cast<std::size_t>((y - ruler) / model.row_height);
    return index < model.rows.size() ? std::optional<std::size_t>(index) : std::nullopt;
}

std::optional<std::size_t> span_at(const Model& model, const View& view, Point at) noexcept {
    const auto row = at.x < header ? std::nullopt : row_at(model, at.y);
    if (!row) return std::nullopt;
    std::optional<std::size_t> hit;
    for (std::size_t index = 0; index < model.spans.size(); ++index) {
        const Span& span = model.spans[index];
        if (span.row == *row && at.x >= x_of(view, span.start) - 2 && at.x <= x_of(view, span.start + span.length) + 2) hit = index;
    }
    return hit;
}

Snapped snapped(const Model& model, const View& view, double seconds, std::span<const std::size_t> dragged) noexcept {
    const double reach = snap_reach / std::max(1e-6, view.zoom);
    double best = reach;
    std::optional<double> line;
    const auto offer = [&](double moment) {
        if (const double away = std::abs(moment - seconds); away <= best) best = away, line = moment;
    };
    for (std::size_t index = 0; index < model.spans.size(); ++index)
        if (!std::ranges::contains(dragged, index)) offer(model.spans[index].start), offer(model.spans[index].start + model.spans[index].length);
    offer(view.time);
    const auto near = std::ranges::lower_bound(model.markers, seconds - reach, {}, &Marker::at);
    for (auto it = near; it != model.markers.end() && it->at <= seconds + reach; ++it) offer(it->at);
    if (line) return {*line, line};
    return {to_frame(model, seconds), std::nullopt};
}

Placed placed(const Model& model, const Gesture& gesture, std::size_t index) noexcept {
    const Span& span = model.spans[index];
    Placed out{span.start, span.length, span.row};
    if (gesture.grip == Grip::whole && std::ranges::contains(gesture.spans, index)) {
        out.start += gesture.shift;
        if (index == gesture.span) out.row = gesture.to_row;
    } else if (index == gesture.span && gesture.grip == Grip::begin) {
        out.start += gesture.shift, out.length -= gesture.shift;
    } else if (index == gesture.span && gesture.grip == Grip::end) {
        out.length += gesture.shift;
    }
    return out;
}

Done pointer(const Model& model, const View& view, Gesture& gesture, std::span<const std::size_t> chosen, const PointerEvent& event, Point local, bool several) {
    Done out;
    const bool free = event.mods.has(primary_modifier());
    if (event.kind == PointerKind::down) {
        if (event.button != MouseButton::left) return out;
        gesture = {};
        gesture.from = gesture.at = local;
        out.consumed = true;
        if (local.y < ruler || local.x < header) {  // the ruler (or the heads): the playhead
            if (local.x >= header) {
                gesture.grip = Grip::playhead;
                gesture.from_time = view.time;
                out.sought = std::max(0.0, to_frame(model, time_at(view, local.x)));
                out.capture = true;
            }
            return out;
        }
        out.repaint = true;
        const bool shift = several && event.mods.has(Modifier::shift);
        const auto hit = span_at(model, view, local);
        if (!hit) {
            if (!shift) out.selected = std::vector<std::size_t>{};
            if (several) gesture.grip = Grip::box, out.capture = true;
            return out;
        }
        const Span& span = model.spans[*hit];
        std::vector<std::size_t> next(chosen.begin(), chosen.end());
        if (shift) {
            if (std::ranges::contains(next, *hit)) std::erase(next, *hit);
            else next.push_back(*hit);
        } else if (!several || !std::ranges::contains(next, *hit)) {
            next = {*hit};
        }
        const bool held = std::ranges::contains(next, *hit);
        out.selected = next;
        if (!held) return out;
        const float left = x_of(view, span.start), right = x_of(view, span.start + span.length);
        const bool near_left = local.x - left <= edge, near_right = right - local.x <= edge;
        Grip grip = Grip::none;
        if (near_left && span.begins) grip = Grip::begin;
        else if (near_right && (span.ends || span.stretches)) grip = Grip::end;
        else if (span.moves) grip = Grip::whole;
        if (grip == Grip::none) return out;
        gesture.grip = grip;
        gesture.span = *hit;
        gesture.to_row = span.row;
        gesture.stretch = grip == Grip::end && span.stretches && (event.mods.has(Modifier::alt) || !span.ends);
        if (grip == Grip::whole)
            for (const std::size_t each : next) {
                if (model.spans[each].moves) gesture.spans.push_back(each);
            }
        else
            gesture.spans = {*hit};
        out.capture = true;
        return out;
    }
    if (gesture.grip == Grip::none) return out;
    if (event.kind == PointerKind::move) {
        gesture.at = local;
        gesture.moved = gesture.moved || std::abs(local.x - gesture.from.x) >= 3 || std::abs(local.y - gesture.from.y) >= 3;
        out.consumed = out.repaint = true;
        if (gesture.grip == Grip::playhead) {
            out.sought = std::max(0.0, to_frame(model, time_at(view, local.x)));
            return out;
        }
        if (gesture.grip == Grip::box) return out;
        const Span& span = model.spans[gesture.span];
        const double by = static_cast<double>(local.x - gesture.from.x) / std::max(1e-6, view.zoom), frame = 1 / rate_of(model);
        gesture.line.reset();
        // The edge of the held one that leads: its start (moved, or its beginning dragged) or its end.
        const auto snap = [&](double moment) -> Snapped { return free ? Snapped{moment, std::nullopt} : snapped(model, view, moment, gesture.spans); };
        if (gesture.grip == Grip::begin) {
            const Snapped start = snap(span.start + by);
            gesture.shift = std::clamp(start.time - span.start, -span.start, std::max(0.0, span.length - frame));
            gesture.line = start.line;
        } else if (gesture.grip == Grip::end) {
            const Snapped end = snap(span.start + span.length + by);
            gesture.shift = std::max(end.time - span.start - span.length, std::min(0.0, frame - span.length));
            gesture.line = end.line;
        } else {
            // By whichever of its two edges comes to a moment; a hand that has not left its frame has not moved it.
            const Snapped start = snap(span.start + by), end = snap(span.start + span.length + by);
            double shift = free ? by : to_frame(model, by);
            if (start.line) shift = start.time - span.start, gesture.line = start.line;
            else if (end.line) shift = end.time - span.start - span.length, gesture.line = end.line;
            double earliest = span.start;
            for (const std::size_t each : gesture.spans) earliest = std::min(earliest, model.spans[each].start);
            gesture.shift = std::max(shift, -earliest);
            if (const auto row = row_at(model, local.y); row && span.changes_row && gesture.spans.size() == 1 && model.rows[*row].kind == model.rows[span.row].kind) gesture.to_row = *row;
        }
        return out;
    }
    if (event.kind != PointerKind::up && event.kind != PointerKind::cancel) return out;
    const Gesture done = std::exchange(gesture, {});
    out.consumed = out.repaint = out.release = true;
    const bool up = event.kind == PointerKind::up;
    if (done.grip == Grip::playhead) {
        if (!up) out.sought = done.from_time;  // taken away: back
    } else if (done.grip == Grip::box) {
        if (up && done.moved) {
            const double low = time_at(view, std::min(done.from.x, done.at.x)), high = time_at(view, std::max(done.from.x, done.at.x));
            const float top = std::min(done.from.y, done.at.y), bottom = std::max(done.from.y, done.at.y);
            std::vector<std::size_t> picked(chosen.begin(), chosen.end());
            for (std::size_t index = 0; index < model.spans.size(); ++index) {
                const Span& span = model.spans[index];
                const float band = ruler + static_cast<float>(span.row) * model.row_height;
                if (span.start <= high && span.start + span.length >= low && band < bottom && band + model.row_height > top && !std::ranges::contains(picked, index)) picked.push_back(index);
            }
            out.selected = std::move(picked);
        }
    } else if (up && (done.shift != 0 || done.to_row != model.spans[done.span].row)) {
        out.committed = done;
    }
    return out;
}

bool wheel(View& view, const WheelEvent& event, Point local) noexcept {
    if (event.precise && !event.mods.has(Modifier::ctrl) && !event.mods.has(Modifier::meta)) {
        if (std::abs(event.delta.x) <= std::abs(event.delta.y)) return false;
        view.start = std::max(0.0, view.start + static_cast<double>(event.delta.x) / view.zoom);
        return true;
    }
    const double under = time_at(view, local.x);
    view.zoom = std::clamp(view.zoom * std::exp(-static_cast<double>(event.delta.y) * (event.precise ? 0.01 : 0.0025)), zoom_least, zoom_most);
    view.start = under - static_cast<double>(local.x - header) / view.zoom;
    return true;
}

Rect box_in(const Model& model, const View& view, const Placed& where) noexcept {
    const float high = model.row_height, inset = high < 32 ? 2.0f : 4.0f;
    return {x_of(view, where.start), ruler + static_cast<float>(where.row) * high + inset, std::max(2.0f, static_cast<float>(where.length * view.zoom)), high - 2 * inset - 1};
}

void paint(PaintContext& ctx, const Model& model, const View& view, const Gesture& gesture, std::span<const std::size_t> chosen, std::optional<std::size_t> hovered,
           Labels& labels) {
    const Theme& theme = ctx.theme;
    auto& out = ctx.list;
    const float width = ctx.size.width, height = ctx.size.height;
    const double rate = rate_of(model);
    const Color line = theme.color("border"), text = theme.color("text"), head_surface = theme.color("surface_variant"), on_colour = theme.color("on_accent");
    out.push_clip({header, 0, std::max(0.0f, width - header), height});
    // The ruler: a tick every frame when frames are far enough apart, a number every second, 5 or 30 (a minute and
    // more, as far apart as they must be to be read).
    out.fill_rect({header, 0, width - header, ruler}, head_surface);
    const double from = std::max(0.0, time_at(view, header)), to = time_at(view, width);
    if (view.zoom / rate >= 5)
        for (auto frame = static_cast<std::int64_t>(std::floor(from * rate)); static_cast<double>(frame) / rate <= to; ++frame)
            out.fill_rect({x_of(view, static_cast<double>(frame) / rate), ruler - 5, 1, 5}, line);
    std::int64_t every = view.zoom >= 40 ? 1 : view.zoom >= 8 ? 5 : 30;  // seconds between numbers
    while (static_cast<double>(every) * view.zoom < 40) every *= 2;
    std::size_t numbers = 0;
    for (std::int64_t second = static_cast<std::int64_t>(from) / every * every; static_cast<double>(second) <= to; second += every) {
        const float x = x_of(view, static_cast<double>(second));
        out.fill_rect({x, 0, 1, ruler}, line);
        if (numbers >= labels.seconds.size()) labels.seconds.emplace_back(), labels.seconds.back().set_style("caption");
        labels.seconds[numbers].set_text(std::format("{}s", second));
        labels.seconds[numbers++].paint(ctx, {x + 4, 4}, text.with_alpha(0.75f));
    }
    for (std::size_t row = 0; row < model.rows.size(); ++row)
        out.fill_rect({header, ruler + static_cast<float>(row + 1) * model.row_height - 1, width - header, 1}, line, mrender::PixelAlign::device);
    // Where others are on a row, under the spans: their ink across the stretch.
    for (const Other& other : model.others) {
        if (!other.row || *other.row >= model.rows.size()) continue;
        const float top = ruler + static_cast<float>(*other.row) * model.row_height, left = x_of(view, other.from);
        out.fill_rect({left, top, std::max(2.0f, x_of(view, other.to) - left), model.row_height - 1}, agent_ink(theme, other.hue).with_alpha(other.holds ? 0.22f : 0.1f));
    }
    // The spans; those a hand holds are drawn after the others: over them.
    if (labels.spans.size() < model.spans.size()) labels.spans.resize(model.spans.size());
    const auto draw = [&](std::size_t index) {
        const Span& span = model.spans[index];
        const Placed where = placed(model, gesture, index);
        const Rect box = box_in(model, view, where);
        if (box.x > width || box.x + box.width < header) return;
        out.fill_round_rect(box, CornerRadii::all(4), mrender::Paint::solid(kind_colour(theme, span.kind.empty() ? model.rows[span.row].kind : span.kind).with_alpha(span.muted ? 0.35f : 1.0f)));
        // Picked: an outline of the text's colour. Under the pointer: a thinner, lighter one.
        if (std::ranges::contains(chosen, index)) out.stroke_round_rect(box, CornerRadii::all(4), 2, mrender::Paint::solid(text));
        else if (hovered == index && gesture.grip == Grip::none) out.stroke_round_rect(box, CornerRadii::all(4), 1.5f, mrender::Paint::solid(text.with_alpha(0.55f)));
        // Its fades: ramps drawn as shade across its corners.
        const auto ramp = [&](double seconds, bool start) {
            if (seconds <= 0) return;
            const float run = static_cast<float>(seconds * view.zoom);
            mrender::Path corner;
            if (start) corner.move_to({box.x, box.y}).line_to({box.x + run, box.y}).line_to({box.x, box.y + box.height}).close();
            else corner.move_to({box.x + box.width, box.y}).line_to({box.x + box.width - run, box.y}).line_to({box.x + box.width, box.y + box.height}).close();
            out.fill_path(corner, mrender::FillRule::nonzero, mrender::Paint::solid(theme.color("scrim").with_alpha(0.3f)));
        };
        ramp(span.fade_in, true);
        ramp(span.fade_out, false);
        for (const double key : span.keys) {
            const float x = x_of(view, where.start + key), y = box.y + box.height - 6;
            if (x < box.x || x > box.x + box.width) continue;
            mrender::Path diamond;
            diamond.move_to({x, y - 3.5f}).line_to({x + 3.5f, y}).line_to({x, y + 3.5f}).line_to({x - 3.5f, y}).close();
            out.fill_path(diamond, mrender::FillRule::nonzero, mrender::Paint::solid(on_colour));
        }
        // Its name, when there is room, at its beginning or at the left edge of the rows when that has gone past.
        const float named = std::max(box.x, header);
        if (box.x + box.width - named > 24) {
            labels.spans[index].set_text(span.label);
            out.push_clip(box);
            labels.spans[index].paint(ctx, {named + 6, box.y + (model.row_height < 32 ? (box.height - 16) / 2 : 4)}, on_colour);
            out.pop_clip();
        }
    };
    const auto held = [&](std::size_t index) {
        return gesture.grip != Grip::none && gesture.grip != Grip::playhead && gesture.grip != Grip::box && std::ranges::contains(gesture.spans, index);
    };
    for (std::size_t index = 0; index < model.spans.size(); ++index)
        if (!held(index)) draw(index);
    for (std::size_t index = 0; index < model.spans.size(); ++index)
        if (held(index)) draw(index);
    // Where others are on a span: an outline in their ink, doubled when they hold it.
    for (const Other& other : model.others) {
        if (!other.span || *other.span >= model.spans.size()) continue;
        const Placed where = placed(model, gesture, *other.span);
        const Rect under = box_in(model, view, where);
        const Rect box{under.x - 2, under.y - 2, under.width + 4, under.height + 4};
        out.stroke_round_rect(box, CornerRadii::all(5), other.holds ? 3.0f : 1.5f, mrender::Paint::solid(agent_ink(theme, other.hue)));
    }
    // The markers: the whole's a flag on the ruler and a line down, a row's a tick on it. Those too near to be told
    // apart are one bar, the darker the more they are.
    const Color mark = theme.color("accent_hover");
    const auto first = std::ranges::lower_bound(model.markers, time_at(view, header - 8), {}, &Marker::at);
    for (auto it = first; it != model.markers.end() && it->at <= to;) {
        const float x = x_of(view, it->at);
        auto next = it + 1;
        if (!it->row) {
            auto last = it;
            while (next != model.markers.end() && !next->row && x_of(view, next->at) - x_of(view, last->at) < marks_apart) last = next++;
            if (next - it > 1) {
                const float dark = std::min(1.0f, 0.3f + static_cast<float>(next - it) / 24.0f);
                out.fill_rect({x, 2, std::max(2.0f, x_of(view, last->at) - x), 8}, mark.with_alpha(dark));
            } else {
                out.fill_rect({x, ruler, 1, height - ruler}, mark.with_alpha(0.5f));
                mrender::Path flag;
                flag.move_to({x, 2}).line_to({x + 8, 6}).line_to({x, 10}).close();
                out.fill_path(flag, mrender::FillRule::nonzero, mrender::Paint::solid(mark));
            }
        }
        it = next;
    }
    // A row's markers, a tick a column of pixels at most.
    std::vector<float> drawn(model.rows.size(), -1e9f);
    for (auto it = first; it != model.markers.end() && it->at <= to; ++it) {
        if (!it->row || *it->row >= model.rows.size()) continue;
        const float x = x_of(view, it->at);
        if (x - drawn[*it->row] < 1) continue;
        drawn[*it->row] = x;
        out.fill_rect({x, ruler + static_cast<float>(*it->row) * model.row_height + model.row_height - 9, 2, 6}, mark);
    }
    // The moment snapped to, and the box being drawn over spans.
    if (gesture.line) out.fill_rect({x_of(view, *gesture.line), ruler, 1, height - ruler}, theme.color("accent"));
    if (gesture.grip == Grip::box && gesture.moved) {
        const Rect box{std::min(gesture.from.x, gesture.at.x), std::min(gesture.from.y, gesture.at.y), std::abs(gesture.at.x - gesture.from.x), std::abs(gesture.at.y - gesture.from.y)};
        out.fill_rect(box, theme.color("accent").with_alpha(0.12f));
        out.stroke_round_rect(box, CornerRadii::all(1), 1, mrender::Paint::solid(theme.color("accent")));
    }
    // The playhead.
    const float head_x = x_of(view, view.time);
    out.fill_rect({head_x - 1, 0, 2, height}, theme.color("danger"));
    mrender::Path head;
    head.move_to({head_x - 6, 0}).line_to({head_x + 6, 0}).line_to({head_x, 8}).close();
    out.fill_path(head, mrender::FillRule::nonzero, mrender::Paint::solid(theme.color("danger")));
    out.pop_clip();
    // The heads: the moment the playhead is at, over them each row's name and kind.
    out.fill_rect({0, 0, header, height}, head_surface);
    out.fill_rect({header - 1, 0, 1, height}, line);
    labels.moment.set_style("caption");
    labels.moment.set_text(std::format("{:.2f} s", view.time));
    labels.moment.paint(ctx, {14, 5}, text);
    if (labels.rows.size() < model.rows.size()) labels.rows.resize(model.rows.size());
    if (labels.icons.size() < model.rows.size()) labels.icons.resize(model.rows.size());
    const float high = model.row_height;
    for (std::size_t row = 0; row < model.rows.size(); ++row) {
        const float y = ruler + static_cast<float>(row) * high;
        const Color ink = model.rows[row].muted ? text.with_alpha(0.45f) : text;
        float named = 14;
        // Its kind: its icon in the kind's colour, else a bar of that colour.
        if (labels.icons[row].set(theme, model.rows[row].icon)) {
            constexpr float side = 14;
            labels.icons[row].paint(ctx, {8, y + (high - side) / 2, side, side}, kind_colour(theme, model.rows[row].kind));
            named = 28;
        } else {
            const float inset = high < 32 ? 4.0f : 8.0f;
            out.fill_rect({4, y + inset, 4, high - 2 * inset}, kind_colour(theme, model.rows[row].kind));
        }
        labels.rows[row].set_text(model.rows[row].label);
        out.push_clip({0, y, header - 4, high});
        labels.rows[row].paint(ctx, {named, y + (high < 32 ? (high - 16) / 2 : 12)}, ink);
        out.pop_clip();
    }
}

}  // namespace omui::lanes
