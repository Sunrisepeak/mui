module omui.ui.curve;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import hanim.core;

namespace omui {

namespace {

using curve::Curve;
using curve::Vec;

[[nodiscard]] std::optional<double> number_of(const Value& value) {
    if (!value.is_number()) return std::nullopt;
    const double number = value.as_double();
    if (!std::isfinite(number)) return std::nullopt;
    return number;
}

[[nodiscard]] Curve* find_in(std::vector<Curve>& curves, std::string_view id) {
    const auto at = std::ranges::find(curves, id, &Curve::id);
    return at == curves.end() ? nullptr : &*at;
}

[[nodiscard]] Value keys_value(const Curve& curve) { return curve::write(std::span(&curve, 1)).list()->front().get("keys") ? *curve::write(std::span(&curve, 1)).list()->front().get("keys") : Value{}; }

}  // namespace

std::string CurveEditor::why_not(const Curve& curve) const {
    if (props.disabled) return "the editor is disabled: it shows curves and takes no edit";
    if (curve.locked) return std::format("curve `{}` is locked: unlock it (`locked`: false in `curves`) to edit it", curve.id);
    return {};
}

ActResult CurveEditor::edited(std::string what, std::string curve, std::string item, std::vector<Curve> after, std::string undo_action, Value undo_args) {
    // An edit is not a choice: the chosen key stays the chosen one when keys before it are taken out or put in (D-419),
    // the one of the same time and value; a chosen key that was taken out leaves the one at its place chosen.
    std::optional<curve::Address> chosen = curve::parse_address(props.selected);
    std::optional<curve::Key>     was;
    std::size_t                   count = 0;
    if (chosen && chosen->curve == curve && chosen->kind != curve::Address::Kind::curve)
        if (const Curve* before = curve_named(curves_, curve); before && chosen->key < before->keys.size()) was = before->keys[chosen->key], count = before->keys.size();
    curves_ = std::move(after);
    problem_.clear();
    if (const Curve* now = was ? curve_named(curves_, curve) : nullptr; now && !now->keys.empty()) {
        const auto same = [&](std::size_t index) { return index < now->keys.size() && now->keys[index].at == was->at && now->keys[index].value == was->value; };
        std::size_t at = same(chosen->key) ? chosen->key : 0;
        while (at < now->keys.size() && !same(at)) ++at;
        if (at < now->keys.size() && at != chosen->key) {
            chosen->key = at;
            write_selected(curve::address_of(*chosen));
        } else if (at == now->keys.size() && now->keys.size() < count) {
            write_selected(curve::key_address(curve, std::min(chosen->key, now->keys.size() - 1)));
        }
    }
    write_curves(curve::write(curves_));
    if (attached()) emit_edited(curve, props.curves, item, what);
    changed();
    return ActResult::done(Value(item)).undo_by(std::move(undo_action), std::move(undo_args));
}

void CurveEditor::choose(std::string item) {
    if (props.selected == item) return;
    write_selected(std::move(item));
    changed();
}

// ── The edits ───────────────────────────────────────────────────────────

ActResult CurveEditor::put_key(std::string_view id, std::size_t key, std::optional<double> at, std::optional<double> value, bool snapped) {
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    if (key >= found->keys.size()) return ActResult::fail(std::format("curve `{}` has {} keys: there is no key {}", id, found->keys.size(), key));
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    std::vector<Curve> after = curves_;
    Curve& curve = *find_in(after, id);
    curve::Key& now = curve.keys[key];
    const curve::Key before = now;
    double time = at.value_or(now.at), level = value.value_or(now.value);
    if (snapped) time = curve::snap(time, props.snap_x), level = curve::snap(level, props.snap_y);
    const double lowest = key > 0 ? curve.keys[key - 1].at : -std::numeric_limits<double>::infinity();
    const double highest = key + 1 < curve.keys.size() ? curve.keys[key + 1].at : std::numeric_limits<double>::infinity();
    now.at = std::clamp(time, lowest, highest);
    now.value = level;
    return edited("move_key", curve.id, curve::key_address(id, key), std::move(after), "move_key",
                  Value{}.set("curve", std::string(id)).set("key", static_cast<std::int64_t>(key)).set("at", before.at).set("value", before.value));
}

ActResult CurveEditor::put_handle(std::string_view id, std::size_t key, int handle, std::optional<double> x, std::optional<double> y) {
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    if (key + 1 >= found->keys.size()) return ActResult::fail(std::format("curve `{}` has {} keys: there is no easing after key {}", id, found->keys.size(), key));
    if (handle != 1 && handle != 2) return ActResult::fail("a handle is 1 or 2");
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    std::vector<Curve> after = curves_;
    Curve& curve = *find_in(after, id);
    const hanim::Ease before = curve.keys[key].ease;
    const std::array<double, 4> now = curve::fit_bezier(before).p;
    const std::size_t base = handle == 2 ? 2 : 0;
    curve.keys[key].ease = curve::with_handle(before, handle, x.value_or(now[base]), y.value_or(now[base + 1]));
    return edited("set_handle", curve.id, curve::handle_address(id, key, handle), std::move(after), "set_ease",
                  Value{}.set("curve", std::string(id)).set("key", static_cast<std::int64_t>(key)).set("ease", hanim::to_string(before)));
}

ActResult CurveEditor::nudge_item(const curve::Address& address, double dx, double dy) {
    const Curve* found = curve_named(curves_, address.curve);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", address.curve));
    if (address.kind == curve::Address::Kind::key) {
        if (address.key >= found->keys.size()) return ActResult::fail(std::format("there is no key {} on `{}`", address.key, address.curve));
        const curve::Key& key = found->keys[address.key];
        return put_key(address.curve, address.key, key.at + dx, key.value + dy, true);
    }
    if (address.kind != curve::Address::Kind::handle) return ActResult::fail("a curve is not nudged: choose a key or a handle (`select`)");
    if (address.key + 1 >= found->keys.size()) return ActResult::fail(std::format("there is no easing after key {} of `{}`", address.key, address.curve));
    const auto at = curve::handle_position(found->keys[address.key], found->keys[address.key + 1], address.handle);
    if (!at) return ActResult::fail(std::format("the easing after key {} is `{}`, no Bézier: `to_bezier` first", address.key, hanim::to_string(found->keys[address.key].ease)));
    Vec moved{at->x + dx, at->y + dy};
    moved = {curve::snap(moved.x, props.snap_x), curve::snap(moved.y, props.snap_y)};
    const auto square = curve::handle_square(found->keys[address.key], found->keys[address.key + 1], moved);
    if (!square) return ActResult::fail("the stretch has no time or no change to place a control against");
    return put_handle(address.curve, address.key, address.handle, square->x, square->y);
}

ActResult CurveEditor::move_key(ActContext&, const MoveKeyArgs& args) {
    const Value* id = &args.curve;
    if (id->as_string().empty()) return ActResult::fail("`move_key` takes the curve and the key: {\"curve\": \"ease\", \"key\": 1, \"at\": 0.5, \"value\": 0.8}");
    return put_key(id->as_string(), static_cast<std::size_t>(std::max<std::int64_t>(0, args.key.as_int(0))), number_of(args.at), number_of(args.value), false);
}

ActResult CurveEditor::set_handle(ActContext&, const SetHandleArgs& args) {
    if (args.curve.as_string().empty()) return ActResult::fail("`set_handle` takes the curve, the key, the handle (1 or 2) and x, y: {\"curve\": \"ease\", \"key\": 0, \"handle\": 1, \"x\": 0.2, \"y\": 0}");
    return put_handle(args.curve.as_string(), static_cast<std::size_t>(std::max<std::int64_t>(0, args.key.as_int(0))), static_cast<int>(args.handle.as_int(1)), number_of(args.x), number_of(args.y));
}

ActResult CurveEditor::set_ease(ActContext&, const SetEaseArgs& args) {
    const std::string_view id = args.curve.as_string();
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    const auto key = static_cast<std::size_t>(std::max<std::int64_t>(0, args.key.as_int(0)));
    if (key + 1 >= found->keys.size()) return ActResult::fail(std::format("curve `{}` has {} keys: there is no easing after key {}", id, found->keys.size(), key));
    const auto ease = hanim::parse_ease(args.ease.as_string());
    if (!ease) return ActResult::fail(std::format("cannot read `{}` as an easing: \"linear\", \"out_cubic\", \"cubic-bezier(0.2, 0, 0, 1)\", \"steps(4)\" …", args.ease.as_string()));
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    std::vector<Curve> after = curves_;
    const hanim::Ease before = found->keys[key].ease;
    find_in(after, id)->keys[key].ease = *ease;
    return edited("set_ease", std::string(id), curve::key_address(id, key), std::move(after), "set_ease",
                  Value{}.set("curve", std::string(id)).set("key", static_cast<std::int64_t>(key)).set("ease", hanim::to_string(before)));
}

ActResult CurveEditor::to_bezier(ActContext& ctx, const ToBezierArgs& args) {
    const Curve* found = curve_named(curves_, args.curve.as_string());
    const auto key = static_cast<std::size_t>(std::max<std::int64_t>(0, args.key.as_int(0)));
    if (!found || key + 1 >= found->keys.size()) return ActResult::fail(std::format("there is no easing after key {} of `{}`", key, args.curve.as_string()));
    return set_ease(ctx, {args.curve, Value(hanim::to_string(curve::fit_bezier(found->keys[key].ease))), args.key});
}

// A key put on `id` at `time`, on the line: a cubic Bézier easing it falls in is cut exactly there.
ActResult CurveEditor::put_new_key(std::string_view id, double time) {
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    if (!(time >= found->keys.front().at && time <= found->keys.back().at))
        return ActResult::fail(std::format("{} is outside curve `{}` (from {} to {}): a key is added between its keys", time, id, found->keys.front().at, found->keys.back().at));
    std::size_t index = 1;
    while (index < found->keys.size() - 1 && found->keys[index].at <= time) ++index;  // after the keys of the same time
    const curve::Key from = found->keys[index - 1];
    const curve::Key to = found->keys[index];
    curve::Key before_key = from, made{time, curve::value_at(*found, time), hanim::ease::linear};
    if (to.at > from.at)
        if (const auto split = curve::split_bezier(from.ease, (time - from.at) / (to.at - from.at))) {
            before_key.ease = split->before;
            made.value = from.value + (to.value - from.value) * split->progress;
            made.ease = split->after;
        }
    std::vector<Curve> after = curves_;
    Curve& curve = *find_in(after, id);
    curve.keys[index - 1] = before_key;
    curve.keys.insert(curve.keys.begin() + static_cast<std::ptrdiff_t>(index), made);
    return edited("add_key", std::string(id), curve::key_address(id, index), std::move(after), "set_keys", Value{}.set("curve", std::string(id)).set("keys", keys_value(*found)));
}

ActResult CurveEditor::add_key(ActContext&, const AddKeyArgs& args) {
    const auto time = number_of(args.at);
    if (args.curve.as_string().empty() || !time) return ActResult::fail("`add_key` takes the curve and a time: {\"curve\": \"ease\", \"at\": 0.5}");
    return put_new_key(args.curve.as_string(), *time);
}

ActResult CurveEditor::insert_key(ActContext&) {
    const auto chosen = curve::parse_address(props.selected);
    if (!chosen || chosen->kind != curve::Address::Kind::key) return ActResult::fail("`insert_key` adds a key after the chosen key: `select` one first (\"ease.k0\")");
    const Curve* found = curve_named(curves_, chosen->curve);
    if (!found || chosen->key + 1 >= found->keys.size()) return ActResult::fail("the chosen key is the last: nothing follows it to add a key in");
    ActResult made = put_new_key(chosen->curve, (found->keys[chosen->key].at + found->keys[chosen->key + 1].at) / 2);
    if (made.ok) choose(curve::key_address(chosen->curve, chosen->key + 1));
    return made;
}

ActResult CurveEditor::take_key(std::string_view id, std::size_t index) {
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    if (index >= found->keys.size()) return ActResult::fail(std::format("curve `{}` has {} keys: there is no key {}", id, found->keys.size(), index));
    if (found->keys.size() <= 2) return ActResult::fail(std::format("curve `{}` has two keys and keeps them: a curve is two keys at least", id));
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    std::vector<Curve> after = curves_;
    Curve& curve = *find_in(after, id);
    curve.keys.erase(curve.keys.begin() + static_cast<std::ptrdiff_t>(index));
    ActResult result = edited("remove_key", std::string(id), curve::key_address(id, index), std::move(after), "set_keys", Value{}.set("curve", std::string(id)).set("keys", keys_value(*found)));
    return result;
}

ActResult CurveEditor::remove_key(ActContext&, const RemoveKeyArgs& args) {
    if (args.curve.as_string().empty() || !args.key.is_number()) return ActResult::fail("`remove_key` takes the curve and the key: {\"curve\": \"ease\", \"key\": 1}");
    return take_key(args.curve.as_string(), static_cast<std::size_t>(std::max<std::int64_t>(0, args.key.as_int(0))));
}

ActResult CurveEditor::delete_key(ActContext&) {
    const auto chosen = curve::parse_address(props.selected);
    if (!chosen || chosen->kind != curve::Address::Kind::key) return ActResult::fail("`delete_key` takes the chosen key out: `select` one first (\"ease.k1\")");
    return take_key(chosen->curve, chosen->key);
}

ActResult CurveEditor::deselect(ActContext&) {
    choose({});
    return ActResult::done();
}

ActResult CurveEditor::set_keys(ActContext&, const SetKeysArgs& args) {
    const std::string_view id = args.curve.as_string();
    const Curve* found = curve_named(curves_, id);
    if (!found) return ActResult::fail(std::format("there is no curve `{}`", id));
    if (const std::string why = why_not(*found); !why.empty()) return ActResult::fail(why);
    // The keys as a curve to read: its problems are said as a curve's.
    auto parsed = curve::read(Value::List{Value{}.set("id", std::string(id)).set("keys", args.keys)});
    if (!parsed) return ActResult::fail(parsed.error());
    std::vector<Curve> after = curves_;
    Curve& curve = *find_in(after, id);
    curve.keys = std::move((*parsed)[0].keys);
    return edited("set_keys", std::string(id), std::string(id), std::move(after), "set_keys", Value{}.set("curve", std::string(id)).set("keys", keys_value(*found)));
}

ActResult CurveEditor::nudge(ActContext&, const NudgeArgs& args) {
    const auto chosen = curve::parse_address(props.selected);
    if (!chosen || chosen->kind == curve::Address::Kind::curve) return ActResult::fail("nothing to nudge is chosen: `select` a key (\"ease.k1\") or a handle (\"ease.h0.1\") first");
    return nudge_item(*chosen, number_of(args.dx).value_or(0), number_of(args.dy).value_or(0));
}

// ── Choosing and the view ───────────────────────────────────────────────

ActResult CurveEditor::select(ActContext&, const Value& item) {
    const std::string wanted(item.as_string());
    if (!wanted.empty()) {
        const auto address = curve::parse_address(wanted);
        const Curve* found = address ? curve_named(curves_, address->curve) : nullptr;
        if (!found) return ActResult::fail(std::format("there is no curve `{}`: the curves are {}", address ? address->curve : wanted, [&] {
            std::string names;
            for (const Curve& curve : curves_) names += (names.empty() ? "" : ", ") + curve.id;
            return names.empty() ? std::string("none") : names;
        }()));
        if (address->kind != curve::Address::Kind::curve) {
            const auto items = items_of(*found);
            if (std::ranges::find(items, wanted) == items.end())
                return ActResult::fail(std::format("`{}` is not an item of curve `{}` (its items: {})", wanted, found->id, [&] {
                    std::string names;
                    for (const std::string& one : items) names += (names.empty() ? "" : ", ") + one;
                    return names;
                }()));
        }
    }
    choose(wanted);
    return ActResult::done(Value(props.selected));
}

ActResult CurveEditor::step(int direction) {
    if (curves_.empty()) return ActResult::fail("there are no curves");
    const auto chosen = curve::parse_address(props.selected);
    const Curve* curve = chosen ? curve_named(curves_, chosen->curve) : &curves_.front();
    if (!curve) curve = &curves_.front();
    const std::vector<std::string> items = items_of(*curve);
    const auto now = std::ranges::find(items, props.selected);
    std::int64_t at = now == items.end() ? (direction > 0 ? -1 : static_cast<std::int64_t>(items.size())) : now - items.begin();
    at += direction;
    if (at < 0 || at >= static_cast<std::int64_t>(items.size())) return ActResult::fail(direction > 0 ? "that is the last item of the curve" : "that is the first item of the curve");
    choose(items[static_cast<std::size_t>(at)]);
    return ActResult::done(Value(props.selected));
}

ActResult CurveEditor::step_curve(int direction) {
    if (curves_.empty()) return ActResult::fail("there are no curves");
    const auto chosen = curve::parse_address(props.selected);
    std::int64_t at = -1;
    if (chosen)
        for (std::size_t index = 0; index < curves_.size(); ++index)
            if (curves_[index].id == chosen->curve) at = static_cast<std::int64_t>(index);
    const auto count = static_cast<std::int64_t>(curves_.size());
    at = at < 0 ? (direction > 0 ? 0 : count - 1) : ((at + direction) % count + count) % count;
    choose(curves_[static_cast<std::size_t>(at)].id);
    return ActResult::done(Value(props.selected));
}

ActResult CurveEditor::next_item(ActContext&) { return step(1); }
ActResult CurveEditor::previous_item(ActContext&) { return step(-1); }
ActResult CurveEditor::next_curve(ActContext&) { return step_curve(1); }
ActResult CurveEditor::previous_curve(ActContext&) { return step_curve(-1); }

ActResult CurveEditor::zoom(ActContext&, const ZoomArgs& args) {
    const double factor = number_of(args.factor).value_or(1);
    if (!(factor > 0) || factor > 1e6) return ActResult::fail("`zoom` takes a factor above 0: {\"factor\": 2} zooms in twice, {\"factor\": 0.5} out");
    const View v = view();
    const double span_x = (v.x_max - v.x_min) / factor, span_y = (v.y_max - v.y_min) / factor;
    if (span_x < 1e-6 || span_y < 1e-6 || span_x > 1e9 || span_y > 1e9) return ActResult::fail("the view cannot go further in or out");
    zoom_about(factor, factor, {number_of(args.x).value_or((v.x_min + v.x_max) / 2), number_of(args.y).value_or((v.y_min + v.y_max) / 2)});
    return ActResult::done();
}

ActResult CurveEditor::pan(ActContext&, const PanArgs& args) {
    const View v = view();
    const double dx = number_of(args.dx).value_or(0), dy = number_of(args.dy).value_or(0);
    write_view(v.x_min + dx, v.x_max + dx, v.y_min + dy, v.y_max + dy);
    return ActResult::done();
}

ActResult CurveEditor::fit(ActContext&) {
    curve::Extent all;
    for (const Curve& curve : curves_) {
        const curve::Extent one = curve::extent_of(curve);
        if (one.empty()) continue;
        all.include(one.low), all.include(one.high);
    }
    if (all.empty()) return ActResult::fail("there are no curves to fit");
    const auto room = [](double low, double high) {
        const double span = high - low > 1e-9 ? high - low : 1.0;
        return std::pair{low - span * 0.08, high + span * 0.08};
    };
    const auto [x_min, x_max] = room(all.low.x, all.high.x);
    const auto [y_min, y_max] = room(all.low.y, all.high.y);
    write_view(x_min, x_max, y_min, y_max);
    return ActResult::done();
}

}  // namespace omui
