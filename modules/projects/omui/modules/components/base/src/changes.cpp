// What a design changed, as elements (omui.ui.base:changes; LD4).
module omui.ui.base;

import std;
import omui.core;
import omui.view;
import meng.agent;
import mlibs.log;

namespace omui {

namespace {

// The words the elements say, in the languages the framework speaks.
constexpr std::string_view changes_en = R"({"$format": "messages@1", "messages": {"changes": {
  "mark": "Changes: lines added {$added}, removed {$removed}", "title": "Changes since the last save", "none": "Nothing changed since the last save",
  "everyone": "Everyone", "you": "You", "follow": "Follow the newest", "take_back": "Take back", "show_where": "Show where",
  "earlier": "and {$count} earlier", "more": "more lines: {$count}", "steps": "Steps", "window": "Changes — {$application}",
  "step": "{$who}: {$words}, {$path} line {$line}, added {$added}, removed {$removed}",
  "added": "Added, line {$line}: {$text}", "removed": "Removed, line {$line}: {$text}"}}})";
constexpr std::string_view changes_zh_hans = R"({"$format": "messages@1", "messages": {"changes": {
  "mark": "改动：增加 {$added} 行，删去 {$removed} 行", "title": "自上次保存以来的改动", "none": "自上次保存以来没有改动",
  "everyone": "所有人", "you": "你", "follow": "跟随最新一步", "take_back": "撤回", "show_where": "在画面上指出",
  "earlier": "更早还有 {$count} 步", "more": "还有 {$count} 行", "steps": "步骤", "window": "改动 — {$application}",
  "step": "{$who}：{$words}，{$path} 第 {$line} 行，增加 {$added} 行，删去 {$removed} 行",
  "added": "增加，第 {$line} 行：{$text}", "removed": "删去，第 {$line} 行：{$text}"}}})";
constexpr std::string_view changes_zh_hant = R"({"$format": "messages@1", "messages": {"changes": {
  "mark": "改動：增加 {$added} 行，刪去 {$removed} 行", "title": "自上次儲存以來的改動", "none": "自上次儲存以來沒有改動",
  "everyone": "所有人", "you": "你", "follow": "跟隨最新一步", "take_back": "撤回", "show_where": "在畫面上指出",
  "earlier": "更早還有 {$count} 步", "more": "還有 {$count} 行", "steps": "步驟", "window": "改動 — {$application}",
  "step": "{$who}：{$words}，{$path} 第 {$line} 行，增加 {$added} 行，刪去 {$removed} 行",
  "added": "增加，第 {$line} 行：{$text}", "removed": "刪去，第 {$line} 行：{$text}"}}})";

void changes_words() {
    static const bool added = [] {
        Languages& all = languages();
        for (const auto& [tag, json] :
             {std::pair{"en", changes_en}, std::pair{"zh-Hans", changes_zh_hans},
              std::pair{"zh-Hant", changes_zh_hant}})
            if (auto locale = mlibs::i18n::Locale::parse(tag))
                if (auto read =
                        all.add_messages(*locale, json,
                                         std::format("omui.ui.base.changes.{}.messages.xdef.json",
                                                     tag));
                    !read)
                    for (const auto& problem : read.error())
                        mlibs::log::warn("{}", problem.text());
        return true;
    }();
    (void)added;
}

std::string word(std::string_view key, Value args = {}) {
    return translate(std::format("changes.{}", key), args);
}

// The participants of the steps in the order they first stepped: the number each is drawn by (its
// colour).
std::vector<std::string> participants(const std::vector<DesignStep>& steps) {
    std::vector<std::string> out;
    for (const DesignStep& step : steps)
        if (!std::ranges::contains(out, step.who))
            out.push_back(step.who);
    return out;
}

// Whose a step is, drawn: a disc of its colour with its initial.
Element disc(const std::string& who, const std::vector<std::string>& all, double size) {
    const auto at = std::ranges::find(all, who);
    return avatar({.name = participant_said(who),
                   .participant = static_cast<std::int64_t>(at == all.end() ? 0 : at - all.begin()),
                   .size = size});
}

std::string place(const DesignStep& step) {
    return std::format("{}:{}", step.path, step.line);
}

std::string step_said(const DesignStep& step) {
    return word("step", Value{}
                            .set("who", participant_said(step.who))
                            .set("words", step.say)
                            .set("path", step.path)
                            .set("line", std::to_string(step.line))
                            .set("added", static_cast<std::int64_t>(step.added))
                            .set("removed", static_cast<std::int64_t>(step.removed)));
}

Element muted(std::string text, std::string id = {}) {
    return omui::text(
        {.id = std::move(id), .text = std::move(text), .style = "caption", .color = "text_muted"});
}

// A line of a step's diff: its number, the sign that says what it is, and the line, in the code
// style. The colour says it again; the sign and the label say it without it.
Element diff_line(bool added, std::size_t number, const std::string& line) {
    const Value said = Value{}.set("line", std::to_string(number)).set("text", line);
    return row({.padding = Edges(0.0f, 6.0f),
                .gap = 8,
                .align = "start",
                .background = added ? "#16a34a24" : "#dc262624",
                .label = word(added ? "added" : "removed", said)},
               {text({.text = std::to_string(number),
                      .style = "code",
                      .color = "text_muted",
                      .align = "end",
                      .selectable = false,
                      .width = 34}),
                text({.text = added ? "+" : "−",
                      .style = "code",
                      .color = added ? "success" : "danger",
                      .selectable = false,
                      .width = 10}),
                text({.text = line, .style = "code", .grow = 1})});
}

constexpr std::size_t diff_lines = 300;  // of one step, drawn at most; the rest are counted

std::vector<Element> diff_of(const DesignStep& step) {
    std::vector<Element> out;
    std::size_t drawn = 0, left = 0;
    for (std::size_t index = 0; index < step.hunks.size(); ++index) {
        const meng::agent::TextHunk& hunk = step.hunks[index];
        std::vector<Element> lines;
        for (std::size_t at = 0; at < hunk.removed.size(); ++at)
            if (drawn < diff_lines)
                lines.push_back(diff_line(false, hunk.before_line + at, hunk.removed[at])), ++drawn;
            else
                ++left;
        for (std::size_t at = 0; at < hunk.added.size(); ++at)
            if (drawn < diff_lines)
                lines.push_back(diff_line(true, hunk.line + at, hunk.added[at])), ++drawn;
            else
                ++left;
        if (!lines.empty())
            out.push_back(column({.id = std::format("hunk-{}", index),
                                  .padding = Edges(4.0f, 0.0f),
                                  .background = "surface",
                                  .radius = 6},
                                 std::move(lines)));
    }
    if (left > 0)
        out.push_back(muted(word("more", Value{}.set("count", static_cast<std::int64_t>(left)))));
    return out;
}

// The step shown: the chosen one, else the newest of those listed.
const DesignStep* chosen_of(const DesignChanges& model, const ChangesShown& shown) {
    if (shown.chosen != 0)
        for (const DesignStep& step : model.steps)
            if (step.id == shown.chosen)
                return &step;
    for (const DesignStep& step : model.steps | std::views::reverse)
        if (shown.who.empty() || step.who == shown.who)
            return &step;
    return nullptr;
}

// The two panes of the view: side by side where there is room for both, else the list above the
// lines.
class ChangesPanes {
public:
    static constexpr std::string_view name = "changes_panes";

    void mount(Services& services, NodeId node) {
        services_ = &services, node_ = node;
    }
    bool set_prop(std::string_view, const Value&) {
        return false;
    }
    [[nodiscard]] Value get_prop(std::string_view) const {
        return {};
    }
    void style(const Theme&, mlibs::layout::Style& s) const {
        s.direction = narrow_ ? mlibs::layout::Direction::column : mlibs::layout::Direction::row;
        s.row_gap = s.column_gap = 8;
    }
    void laid_out() {
        const bool narrow = services_->bounds(node_).width < 560;
        if (narrow == narrow_)
            return;
        narrow_ = narrow;
        told.set(narrow);  // the list takes the width, or its side
        services_->restyle(node_);
    }

    Signal<bool> told;  // whether the panes stand one above the other: the view's to read
private:
    Services* services_ = nullptr;
    NodeId node_;
    bool narrow_ = false;
};

}  // namespace

bool operator==(const DesignStep& one, const DesignStep& other) noexcept {
    return one.id == other.id && one.who == other.who && one.say == other.say &&
           one.path == other.path && one.line == other.line && one.added == other.added &&
           one.removed == other.removed && one.node == other.node && one.at == other.at &&
           one.commit == other.commit;
}
bool operator==(const DesignChanges& one, const DesignChanges& other) noexcept {
    return one.added == other.added && one.removed == other.removed && one.steps == other.steps;
}
bool operator==(const ChangesShown& one, const ChangesShown& other) noexcept {
    return one.chosen == other.chosen && one.who == other.who;
}

namespace {

constexpr std::size_t steps_kept =
    200;  // the oldest go; a session's card and window show the newest

}  // namespace

void DesignSteps::record(std::string who, std::string say, std::string path, std::string before,
                         std::string after, std::string node, double at) {
    auto hunks = meng::agent::text_hunks(before, after);
    if (hunks.empty())
        return;
    const meng::agent::LineCounts counts = meng::agent::line_counts(hunks);
    steps_.push_back({.id = next_++,
                      .who = std::move(who),
                      .say = std::move(say),
                      .path = std::move(path),
                      .line = hunks.front().line,
                      .added = counts.added,
                      .removed = counts.removed,
                      .hunks = std::move(hunks),
                      .node = std::move(node),
                      .at = at});
    texts_.push_back({std::move(before), std::move(after)});
    ++unnamed_;
    if (steps_.size() > steps_kept) {
        steps_.erase(steps_.begin());
        texts_.erase(texts_.begin());
        unnamed_ = std::min(unnamed_, steps_.size());
    }
}

void DesignSteps::named(const std::string& commit, const std::string& say) {
    for (std::size_t index = steps_.size() - unnamed_; index < steps_.size(); ++index) {
        steps_[index].commit = commit;
        if (!say.empty())
            steps_[index].say = say;
    }
    unnamed_ = 0;
}

void DesignSteps::clear() {
    steps_.clear();
    texts_.clear();
    unnamed_ = 0;
}

void DesignSteps::drop(std::string_view path) {
    for (std::size_t index = steps_.size(); index-- > 0;)
        if (steps_[index].path == path) {
            if (index >= steps_.size() - unnamed_)
                --unnamed_;
            steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(index));
            texts_.erase(texts_.begin() + static_cast<std::ptrdiff_t>(index));
        }
}

const DesignStep* DesignSteps::find(std::uint64_t id) const {
    const auto found = std::ranges::find(steps_, id, &DesignStep::id);
    return found == steps_.end() ? nullptr : &*found;
}

std::expected<std::string, std::string> DesignSteps::without(std::uint64_t id,
                                                             std::string_view current) const {
    const auto found = std::ranges::find(steps_, id, &DesignStep::id);
    if (found == steps_.end())
        return std::unexpected(std::format("no step {} is listed (design.changes lists them)", id));
    const Texts& texts = texts_[static_cast<std::size_t>(found - steps_.begin())];
    const meng::agent::TextMerge merged =
        meng::agent::merge_text(texts.after, current, texts.before);
    if (merged.conflict)
        return std::unexpected(std::format("step {} cannot be taken back alone: later changes are "
                                           "in the same lines of `{}`",
                                           id, found->path));
    return merged.text;
}

std::string changes_said(std::size_t added, std::size_t removed) {
    return added == 0 && removed == 0 ? std::string() : std::format("+{} −{}", added, removed);
}

std::string changes_window_title(std::string_view application) {
    changes_words();
    return word("window", Value{}.set("application", std::string(application)));
}

std::string participant_said(std::string_view who) {
    changes_words();
    if (who == "person" || who.starts_with("person:"))
        return word("you");
    const auto colon = who.find(':');
    return std::string(colon == std::string_view::npos ? who : who.substr(colon + 1));
}

Element changes_mark(ChangesMarkOptions options) {
    changes_words();
    return dynamic([options = std::move(options)] {
        const DesignChanges& model = options.model.get();
        std::vector<Element> out;
        if (model.added == 0 && model.removed == 0)
            return out;
        out.push_back(
            button({.id = options.id,
                    .icon = "changes",
                    .text = changes_said(model.added, model.removed),
                    .variant = ButtonVariant::ghost,
                    .on_activated = options.on_press,
                    .label = word("mark",
                                  Value{}
                                      .set("added", static_cast<std::int64_t>(model.added))
                                      .set("removed", static_cast<std::int64_t>(model.removed)))}));
        return out;
    });
}

Element changes_card(ChangesCardOptions options) {
    changes_words();
    const std::string id = options.id;
    return column({.id = id,
                   .width = 320.0f,
                   .max_width = Dim(mlibs::layout::Length::percent(100)),
                   .padding = 12,
                   .gap = 10,
                   .background = "surface",
                   .radius = 10,
                   .shadow = "lg"},
                  {dynamic([options = std::move(options)] {
                      const DesignChanges& model = options.model.get();
                      std::vector<Element> out;
                      std::vector<Element> head{text(
                          {.id = "title", .text = word("title"), .style = "label", .grow = 1})};
                      if (const std::string said = changes_said(model.added, model.removed);
                          !said.empty())
                          head.push_back(muted(said, "total"));
                      out.push_back(row({.gap = 8, .align = "center"}, std::move(head)));
                      if (model.steps.empty()) {
                          out.push_back(muted(word("none"), "none"));
                          return out;
                      }
                      const auto all = participants(model.steps);
                      const std::size_t shown = std::min(options.at_most, model.steps.size());
                      for (std::size_t back = 0; back < shown; ++back) {
                          const DesignStep& step = model.steps[model.steps.size() - 1 - back];
                          out.push_back(row({.id = std::format("step-{}", step.id),
                                             .gap = 8,
                                             .align = "start",
                                             .label = step_said(step)},
                                            {disc(step.who, all, 22),
                                             column({.gap = 2, .grow = 1, .shrink = 1},
                                                    {text({.text = step.say,
                                                           .style = "label",
                                                           .max_lines = 2}),
                                                     text({.text = place(step),
                                                           .style = "code",
                                                           .color = "text_muted",
                                                           .max_lines = 1})}),
                                             muted(changes_said(step.added, step.removed))}));
                      }
                      if (model.steps.size() > shown)
                          out.push_back(
                              muted(word("earlier",
                                         Value{}.set("count", static_cast<std::int64_t>(
                                                                  model.steps.size() - shown)))));
                      return out;
                  })});
}

Element changes_view(ChangesViewOptions options) {
    changes_words();
    const auto shared = std::make_shared<ChangesViewOptions>(std::move(options));
    const auto set = [shared](ChangesShown next) { shared->shown.set(std::move(next)); };

    // Whose steps are listed, and the way back to following the newest.
    Element head =
        row({.id = "head", .gap = 8, .align = "center", .wrap = "wrap"}, {dynamic([shared, set] {
                const DesignChanges& model = shared->model.get();
                const ChangesShown shown = shared->shown.get();
                std::vector<Element> out;
                const auto all = participants(model.steps);
                if (all.size() > 1) {
                    std::vector<std::string> values{""}, labels{word("everyone")};
                    for (const std::string& who : all)
                        values.push_back(who), labels.push_back(participant_said(who));
                    out.push_back(segmented({.id = "who",
                                             .label = word("title"),
                                             .labels = labels,
                                             .options = values,
                                             .value = shown.who,
                                             .on_changed = [set, shown](std::string who) {
                                                 set({shown.chosen, std::move(who)});
                                             }}));
                }
                if (shown.chosen != 0)
                    out.push_back(button({.id = "follow",
                                          .text = word("follow"),
                                          .variant = ButtonVariant::ghost,
                                          .on_activated = [set, shown] { set({0, shown.who}); }}));
                return out;
            })});

    // The steps, newest first; the chosen one marked. Where the panes are narrow, the list is above
    // the lines.
    Signal<bool> narrow{false};
    Element list =
        scroll({.id = "list",
                .width = derive([narrow] {
                    return narrow.get() ? Dim(mlibs::layout::Length::percent(100)) : Dim(260);
                }),
                .height = derive([narrow] { return narrow.get() ? Dim(220) : Dim(); }),
                .grow = derive([narrow] { return narrow.get() ? 0.0f : 1.0f; }),
                .label = word("steps")},
               {dynamic([shared, set] {
                   const DesignChanges& model = shared->model.get();
                   const ChangesShown shown = shared->shown.get();
                   std::vector<Element> out;
                   const auto all = participants(model.steps);
                   const DesignStep* chosen = chosen_of(model, shown);
                   for (const DesignStep& step : model.steps | std::views::reverse) {
                       if (!shown.who.empty() && step.who != shown.who)
                           continue;
                       const std::uint64_t id = step.id;
                       // Its words as the card's title; whose, where and how much as one line under
                       // them.
                       out.push_back(
                           card({.id = std::format("step-{}", step.id),
                                 .interactive = true,
                                 .selected = chosen == &step,
                                 .title = step.say,
                                 .variant =
                                     chosen == &step ? CardVariant::filled : CardVariant::outlined,
                                 .on_activated = [set, id, shown] { set({id, shown.who}); },
                                 .margin = Edges(3.0f, 0.0f)},
                                {muted(std::format("{} · {} · {}", participant_said(step.who),
                                                   place(step),
                                                   changes_said(step.added, step.removed)),
                                       "place")}));
                   }
                   if (model.steps.empty())
                       out.push_back(muted(word("none"), "none"));
                   return out;
               })});

    // The chosen step: its words, its place, what to do with it, its lines.
    Element detail =
        scroll({.id = "detail", .grow = 3, .gap = 8, .label = word("title")}, {dynamic([shared] {
                   const DesignChanges& model = shared->model.get();
                   const ChangesShown shown = shared->shown.get();
                   std::vector<Element> out;
                   const DesignStep* step = chosen_of(model, shown);
                   if (!step)
                       return out;
                   const std::uint64_t id = step->id;
                   out.push_back(text({.id = "words", .text = step->say, .style = "heading"}));
                   out.push_back(
                       muted(std::format("{} · {} · {}", participant_said(step->who), place(*step),
                                         changes_said(step->added, step->removed)),
                             "place"));
                   std::vector<Element> actions;
                   if (shared->take_back)
                       actions.push_back(
                           button({.id = "take-back",
                                   .text = word("take_back"),
                                   .variant = ButtonVariant::secondary,
                                   .on_activated = [shared, id] { shared->take_back(id); }}));
                   if (shared->show_where && !step->node.empty())
                       actions.push_back(
                           button({.id = "show-where",
                                   .text = word("show_where"),
                                   .variant = ButtonVariant::ghost,
                                   .on_activated = [shared, id] { shared->show_where(id); }}));
                   if (!actions.empty())
                       out.push_back(
                           row({.id = "actions", .gap = 8, .wrap = "wrap"}, std::move(actions)));
                   for (Element& part : diff_of(*step))
                       out.push_back(std::move(part));
                   return out;
               })});

    Element panes;
    panes.type = &component_type<ChangesPanes>();
    panes.id = "panes";
    panes.children = {std::move(list), std::move(detail)};
    panes.configure = [narrow](void* instance) {
        static_cast<ChangesPanes*>(instance)->told = narrow;
    };
    return column({.id = shared->id,
                   .padding = 12,
                   .gap = 10,
                   .grow = 1,
                   .background = "background",
                   .label = word("title")},
                  {std::move(head), std::move(panes)});
}

}  // namespace omui
