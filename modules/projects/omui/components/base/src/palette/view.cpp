module omui.ui.palette;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;

namespace omui {

namespace {

constexpr float palette_w = 520, command_h = 34, palette_rows = 8, outcome_h = 22;

[[nodiscard]] std::string list_of(std::span<const std::string> words, std::size_t most = 12) {
    std::string out;
    for (std::size_t index = 0; index < words.size() && index < most; ++index) out += (out.empty() ? "" : ", ") + words[index];
    if (words.size() > most) out += ", …";
    return out.empty() ? std::string("none") : out;
}

}  // namespace

palette::CommandSet& CatalogPalette::commands() const { return palette::command_set(props.set.empty() ? "default" : props.set); }

const palette::Keymap* CatalogPalette::keymap() const { return props.keymap.empty() ? nullptr : &palette::keymap(props.keymap); }

std::vector<std::string> CatalogPalette::listed() const {
    std::vector<std::string> out;
    for (const Shown& one : shown_) out.push_back(one.id);
    return out;
}

std::vector<std::string> CatalogPalette::conflicts() const {
    std::vector<std::string> out;
    if (const palette::Keymap* map = keymap())
        for (const palette::Conflict& conflict : map->conflicts())
            out.push_back(std::format("{}{} is bound to {}", conflict.keys, conflict.when.empty() ? "" : " in " + conflict.when, list_of(conflict.commands)));
    return out;
}

std::size_t CatalogPalette::first_row() const noexcept {
    const auto rows = static_cast<std::size_t>(palette_rows);
    return chosen_ >= rows ? chosen_ + 1 - rows : 0;
}

std::string CatalogPalette::prompt() const {
    const palette::Command* command = commands().find(pending_);
    if (step_ == Step::confirming && command)
        return std::format("{}: press Enter to run it (it {})", command->id, command->effect == Effect::external ? "reaches outside" : "cannot be taken back");
    if (step_ == Step::asking && command && param_ < command->params.size()) {
        const palette::Param& param = command->params[param_];
        std::string text = std::format("{} ({}{})", param.name, param.type, param.optional ? ", optional: Enter skips" : "");
        if (!param.doc.empty()) text += ": " + param.doc;
        return text;
    }
    return props.placeholder;
}

// ── What is listed ──────────────────────────────────────────────────────

void CatalogPalette::refresh() {
    shown_.clear();
    if (step_ == Step::choosing) {
        const palette::Keymap* map = keymap();
        for (const palette::Command* command : commands().match(props.query)) {
            const std::vector<std::string> keys = map ? map->keys_of(command->id) : std::vector<std::string>{};
            shown_.push_back({command->id, command->title, keys.empty() ? std::string{} : keys.front()});
        }
    } else if (step_ == Step::asking) {
        if (const palette::Command* command = commands().find(pending_); command && param_ < command->params.size())
            for (const std::string& word : command->params[param_].values) shown_.push_back({word, word, {}});
    }
    titles_ = std::vector<parts::Label>(shown_.size());
    keys_ = std::vector<parts::Label>(shown_.size());
    for (std::size_t index = 0; index < shown_.size(); ++index) {
        titles_[index].set_style("body");
        titles_[index].set_text(shown_[index].title);
        keys_[index].set_style("caption");
        keys_[index].set_text(shown_[index].keys);
    }
    chosen_ = std::min(chosen_, shown_.empty() ? 0 : shown_.size() - 1);
    if (!attached()) return;
    services().restyle(node());
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void CatalogPalette::mounted() {
    was_open_ = props.open;
    refresh();
}

void CatalogPalette::prop_changed(CatalogPaletteProp p) {
    if (p == CatalogPaletteProp::query || p == CatalogPaletteProp::set || p == CatalogPaletteProp::keymap) {
        chosen_ = 0;
        refresh();
    }
    if (p != CatalogPaletteProp::open || !attached()) return;
    if (props.open && !was_open_) {
        outcome_.clear();
        step_ = Step::choosing;
        args_ = Value{Value::Map{}};
        typed_.clear();
        chosen_ = 0;
        if (!props.query.empty()) write_query({});  // it opens on no words
        refresh();  // the commands as they are now
        fresh();
        const auto children = services().children(node());
        if (!children.empty()) services().focus(children.front());
    }
    if (!props.open && was_open_) emit_closed();
    was_open_ = props.open;
    services().restyle(node());
    services().invalidate_semantics(node());
}

void CatalogPalette::set_open(bool open) {
    services().set(node(), "open", Value(open));
    if (props.open != open) {
        props.open = open;
        prop_changed(CatalogPaletteProp::open);
    }
}

// The field made again for what it is asking now: its prompt, and the words in it those of the step (not what was typed before).
void CatalogPalette::fresh() {
    services().recompose(node());
    for (const NodeId child : services().children(node())) {
        services().set(child, "text", Value(step_ == Step::choosing ? props.query : typed_));
        break;
    }
}

void CatalogPalette::say(std::string text, bool ok) {
    outcome_ = std::move(text);
    outcome_ok_ = ok;
    services().restyle(node());
    services().invalidate_paint(node());
    services().invalidate_semantics(node());
}

void CatalogPalette::style(const Theme&, mlibs::layout::Style& s) const {
    const float rows = std::min(palette_rows, static_cast<float>(shown_.size()));
    s.display = props.open ? mlibs::layout::Display::flex : mlibs::layout::Display::none;
    s.direction = mlibs::layout::Direction::column;
    s.width = mlibs::layout::pt(palette_w);
    s.padding = {8, 8, 8 + rows * command_h + (outcome_.empty() ? 0.0f : outcome_h), 8};
    s.border = Insets::all(1);
}

std::vector<Element> CatalogPalette::compose() {
    Element field;
    field.type = &component_type<TextBox>();
    field.id = "field";
    field.prop("text", Source{Value(step_ == Step::choosing ? props.query : typed_), {}, {}});
    field.prop("placeholder", Source{Value(prompt()), {}, {}});
    field.prop("label", Source{Value(props.label), {}, {}});
    field.prop("bare", Source{Value(true), {}, {}});
    field.on("changed", [this](const Value& args) {
        const std::string text(args.get("text") ? args.get("text")->as_string() : std::string_view{});
        if (step_ != Step::choosing) {
            typed_ = text;
            return;
        }
        if (text == props.query) return;
        write_query(text);
        chosen_ = 0;
        refresh();
    });
    // The field keeps the arrows, Enter and Escape: they are the palette's while it is open.
    field.on("key_down", [this](const Value& args) {
        const std::string_view key = args.get("key") ? args.get("key")->as_string() : std::string_view{};
        if (key == "Down") chosen_ = shown_.empty() ? 0 : std::min(chosen_ + 1, shown_.size() - 1);
        else if (key == "Up") chosen_ = chosen_ > 0 ? chosen_ - 1 : 0;
        else return;
        services().invalidate_paint(node());
    });
    field.on("submitted", [this](const Value&) {
        ActContext none{services(), node(), Value{}, nullptr, false};
        (void)accept(none);
    });
    return {std::move(field)};
}

// ── Taking a command ────────────────────────────────────────────────────

ActResult CatalogPalette::perform(const palette::Command& command, const Value& args, std::string_view answer, bool close) {
    const std::string id = command.id;
    const palette::Outcome outcome = commands().run(command, args, answer);
    say(outcome.text.empty() && outcome.ok ? std::format("{} ran", id) : outcome.text, outcome.ok);
    if (attached()) emit_ran(id, outcome.ok, outcome_);
    if (!outcome.ok) return ActResult::fail(outcome_);
    if (close) {
        step_ = Step::choosing;
        args_ = Value{Value::Map{}};
        set_open(false);
    }
    return ActResult::done(outcome.data.is_null() ? Value(outcome_) : outcome.data);
}

void CatalogPalette::begin(const palette::Command& command) {
    pending_ = command.id;
    args_ = Value{Value::Map{}};
    param_ = 0;
    typed_.clear();
    outcome_.clear();
    step_ = command.params.empty() ? Step::confirming : Step::asking;
    chosen_ = 0;
    refresh();
    fresh();
}

void CatalogPalette::rewind() {
    step_ = Step::choosing;
    pending_.clear();
    typed_.clear();
    args_ = Value{Value::Map{}};
    outcome_.clear();
    refresh();
    fresh();
}

ActResult CatalogPalette::submit(std::string_view text) {
    const palette::Command* command = commands().find(pending_);
    if (!command) {
        rewind();
        return ActResult::fail("that command is no longer in the set");
    }
    const palette::Param& param = command->params[param_];
    std::string typed(text);
    if (typed.empty() && !param.values.empty() && chosen_ < shown_.size()) typed = shown_[chosen_].id;  // Enter on a closed set's word
    if (typed.empty()) {
        if (!param.optional) {
            say(std::format("`{}` needs a value", param.name), false);
            return ActResult::fail(outcome_);
        }
    } else {
        auto value = palette::read_argument(param, typed);
        if (!value) {
            say(value.error(), false);
            return ActResult::fail(outcome_);
        }
        args_.set(param.name, std::move(*value));
    }
    ++param_;
    typed_.clear();
    outcome_.clear();
    if (param_ >= command->params.size()) {
        if (command->asks()) {
            step_ = Step::confirming;
            chosen_ = 0;
            refresh();
            fresh();
            return ActResult::done(Value("confirm"));
        }
        return perform(*command, args_, "", true);
    }
    chosen_ = 0;
    refresh();
    fresh();
    return ActResult::done(Value("asking"));
}

ActResult CatalogPalette::accept(ActContext&) {
    if (step_ == Step::choosing) {
        if (chosen_ >= shown_.size()) return ActResult::fail("no command matches");
        const palette::Command* command = commands().find(shown_[chosen_].id);
        if (!command) return ActResult::fail("that command is no longer in the set");
        if (command->params.empty() && !command->asks()) return perform(*command, Value{Value::Map{}}, "", true);
        begin(*command);
        return ActResult::done(Value(step_ == Step::asking ? "asking" : "confirm"));
    }
    if (step_ == Step::confirming) {
        const palette::Command* command = commands().find(pending_);
        if (!command) return ActResult::fail("that command is no longer in the set");
        return perform(*command, args_, "yes", true);
    }
    return submit(typed_);
}

ActResult CatalogPalette::reply(ActContext& ctx, const Value& text) {
    if (step_ != Step::asking) return ActResult::fail("nothing is being asked: `accept` a command that takes arguments first, or `run` it with them");
    typed_ = std::string(text.as_string());
    return accept(ctx);
}

ActResult CatalogPalette::run(ActContext&, const RunArgs& args) {
    const palette::Command* command = commands().find(args.command.as_string());
    if (!command) {
        std::vector<std::string> ids;
        for (const palette::Command& one : commands().commands()) ids.push_back(one.id);
        return ActResult::fail(std::format("there is no command `{}` in the set `{}`: the commands are {}", args.command.as_string(), props.set.empty() ? "default" : props.set, list_of(ids)));
    }
    if (command->asks())
        return ActResult::fail(std::format("`{}` {}: run it with `run_confirmed`, answered \"yes\"", command->id, command->effect == Effect::external ? "reaches outside" : "cannot be taken back"));
    return perform(*command, args.args, "", false);
}

ActResult CatalogPalette::run_confirmed(ActContext&, const RunConfirmedArgs& args) {
    const palette::Command* command = commands().find(args.command.as_string());
    if (!command) return ActResult::fail(std::format("there is no command `{}` in the set", args.command.as_string()));
    return perform(*command, args.args, "yes", false);
}

ActResult CatalogPalette::show(ActContext&) {
    set_open(true);
    return ActResult::done().undo_by("dismiss");
}

ActResult CatalogPalette::dismiss(ActContext&) {
    set_open(false);
    return ActResult::done();
}

ActResult CatalogPalette::set_query(ActContext&, const Value& query) {
    if (step_ != Step::choosing) rewind();
    const std::string old = props.query;
    write_query(std::string(query.as_string()));
    chosen_ = 0;
    refresh();
    fresh();  // its field shows the words
    return ActResult::done(Value(props.query)).undo_by("set_query", Value{}.set("query", old));
}

ActResult CatalogPalette::back(ActContext&) {
    if (step_ == Step::choosing) set_open(false);
    else rewind();
    return ActResult::done();
}

ActResult CatalogPalette::next(ActContext&) {
    chosen_ = shown_.empty() ? 0 : std::min(chosen_ + 1, shown_.size() - 1);
    services().invalidate_paint(node());
    return ActResult::done();
}

ActResult CatalogPalette::previous(ActContext&) {
    chosen_ = chosen_ > 0 ? chosen_ - 1 : 0;
    services().invalidate_paint(node());
    return ActResult::done();
}

// ── The picture and what a reader is told ───────────────────────────────

void CatalogPalette::paint(PaintContext& ctx) const {
    const Theme& theme = ctx.theme;
    const Rect box{0, 0, ctx.size.width, ctx.size.height};
    const CornerRadii corners = CornerRadii::all(theme.corner("large", 12)).fitted(ctx.size);
    parts::shadow(ctx, "lg", box, corners);
    ctx.list.fill_round_rect(box, corners, mrender::Paint::solid(theme.color("surface")));
    ctx.list.stroke_round_rect({0.5f, 0.5f, box.width - 1, box.height - 1}, corners, 1, mrender::Paint::solid(theme.color("border")), mrender::PixelAlign::device);
    const float below = (outcome_.empty() ? 0.0f : outcome_h);
    const float top = ctx.size.height - 8 - std::min(palette_rows, static_cast<float>(shown_.size())) * command_h - below;
    ctx.list.fill_rect({8, top - 4, ctx.size.width - 16, 1}, theme.color("border"), mrender::PixelAlign::device);
    const std::size_t first = first_row();  // the rows follow the chosen one
    for (std::size_t index = first; index < shown_.size() && index < first + static_cast<std::size_t>(palette_rows); ++index) {
        const Rect row{8, top + static_cast<float>(index - first) * command_h, ctx.size.width - 16, command_h};
        if (index == chosen_)
            ctx.part({.role = "chosen", .reference = shown_[index].id, .allocation = row, .kind = mrender::PartKind::box},
                     [&] { ctx.list.fill_round_rect(row, CornerRadii::all(6), mrender::Paint::solid(theme.color("accent").with_alpha(0.12f))); });
        const Color ink = index == chosen_ ? theme.color("accent") : theme.color("text");
        const Size text = titles_[index].measure(ctx.services, ink);
        titles_[index].paint(ctx, {row.x + 10, row.y + (row.height - text.height) / 2}, ink);
        if (!shown_[index].keys.empty()) {
            const Color muted = theme.color("text_muted");
            const Size keys = keys_[index].measure(ctx.services, muted);
            keys_[index].paint(ctx, {row.right() - 10 - keys.width, row.y + (row.height - keys.height) / 2}, muted);
        }
    }
    if (!outcome_.empty()) {
        parts::Label said;
        said.set_style("caption");
        said.set_text(outcome_);
        said.paint(ctx, {16, ctx.size.height - 8 - 20}, theme.color(outcome_ok_ ? "text_muted" : "danger"));
    }
}

bool CatalogPalette::on_event(EventContext& ctx, const InputEvent& e) {
    const auto* pointer = std::get_if<PointerEvent>(&e);
    if (!pointer || !props.open) return false;
    const float top = ctx.services.bounds(ctx.node).height - 8 - std::min(palette_rows, static_cast<float>(shown_.size())) * command_h - (outcome_.empty() ? 0.0f : outcome_h);
    if (ctx.local.y < top) return false;
    const auto index = first_row() + static_cast<std::size_t>((ctx.local.y - top) / command_h);
    if (index >= shown_.size()) return false;
    if (pointer->kind == PointerKind::move && index != chosen_) chosen_ = index, ctx.repaint();
    if (pointer->kind == PointerKind::up && pointer->button == MouseButton::left) {
        chosen_ = index;
        (void)services().perform(node(), "accept", Value{});
        return true;
    }
    return pointer->kind == PointerKind::down;
}

void CatalogPalette::semantics(SemanticsContext&, spec::SemanticNode& node) const {
    if (node.name.empty()) node.name = props.label;
    node.states.set(State::expanded, props.open);
    static constexpr std::array<std::string_view, 3> steps{"choosing", "asking", "confirming"};
    Value value;
    value.set("query", props.query).set("step", std::string(steps[static_cast<std::size_t>(step_)]));
    if (step_ != Step::choosing) value.set("command", pending_).set("arguments", args_);
    const std::vector<std::string> clashes = conflicts();
    if (!clashes.empty()) {
        Value::List list;
        for (const std::string& one : clashes) list.emplace_back(one);
        value.set("conflicts", Value(std::move(list)));
    }
    node.value = std::move(value);
    node.description = !outcome_.empty() ? outcome_ : clashes.empty() ? std::string{} : std::format("the keymap `{}` has {} conflict(s): {}", props.keymap, clashes.size(), clashes.front());
}

std::vector<spec::SemanticNode> CatalogPalette::virtual_items(std::string_view path) const {
    std::vector<spec::SemanticNode> out;
    if (!props.open) return out;
    for (const Shown& one : shown_)
        if (auto item = virtual_item(path, one.id)) out.push_back(std::move(*item));
    return out;
}

std::optional<spec::SemanticNode> CatalogPalette::virtual_item(std::string_view path, std::string_view key) const {
    const auto at = std::ranges::find(shown_, key, &Shown::id);
    if (at == shown_.end()) return std::nullopt;
    const palette::Command* command = step_ == Step::choosing ? commands().find(key) : nullptr;
    spec::SemanticNode node;
    node.id = std::format("{}/{}", path, key);
    node.role = Role::option;
    node.name = at->title;
    node.value = Value(at->id);
    node.states.set(State::selected, static_cast<std::size_t>(at - shown_.begin()) == chosen_);
    if (!command) return node;
    std::string takes;
    for (const palette::Param& param : command->params) takes += std::format("{}{} ({}{})", takes.empty() ? "" : ", ", param.name, param.type, param.optional ? ", optional" : "");
    node.description = std::format("{} ({}){}{}", command->operation, spec::name(command->effect), takes.empty() ? "" : "; takes " + takes, at->keys.empty() ? "" : "; keys " + at->keys);
    node.actions.push_back({"activate", Effect::reversible, {}, {}, {}});
    if (command->asks()) node.actions.push_back({"run_confirmed", Effect::external, {}, "yes", {{"args", "any"}}});
    else node.actions.push_back({"run", Effect::reversible, {}, {}, {{"args", "any"}}});
    return node;
}

ActResult CatalogPalette::act_item(ActContext& ctx, std::string_view key, std::string_view action) {
    const palette::Command* command = commands().find(key);
    if (!command) return ActResult::fail(std::format("there is no command `{}`", key));
    const Value args = ctx.args.get("args") ? *ctx.args.get("args") : Value{Value::Map{}};
    if (action == "run") return run(ctx, {.args = args, .command = Value(std::string(key))});
    if (action == "run_confirmed") return run_confirmed(ctx, {.args = args, .command = Value(std::string(key))});
    if (action != "activate") return act(ctx, action);
    if (!command->params.empty() || command->asks())
        return ActResult::fail(std::format("`{}` takes {}: run it with `{}` and its arguments", key, command->params.empty() ? "an answer" : "arguments", command->asks() ? "run_confirmed" : "run"));
    return perform(*command, Value{Value::Map{}}, "", false);
}

}  // namespace omui
