// The design's steps (mstudio.designer:steps; LD4).
module mstudio.designer;

import std;
import omui.core;
import omui.view;
import omui.ui.base;
import meng.agent;
import :steps;

namespace mstudio::designer {

namespace {

constexpr std::size_t steps_kept =
    200;  // the oldest go; a session's card and window show the newest

}  // namespace

void Steps::record(std::string who, std::string say, std::string path, std::string before,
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

void Steps::named(const std::string& commit, const std::string& say) {
    for (std::size_t index = steps_.size() - unnamed_; index < steps_.size(); ++index) {
        steps_[index].commit = commit;
        if (!say.empty())
            steps_[index].say = say;
    }
    unnamed_ = 0;
}

void Steps::clear() {
    steps_.clear();
    texts_.clear();
    unnamed_ = 0;
}

void Steps::drop(std::string_view path) {
    for (std::size_t index = steps_.size(); index-- > 0;)
        if (steps_[index].path == path) {
            if (index >= steps_.size() - unnamed_)
                --unnamed_;
            steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(index));
            texts_.erase(texts_.begin() + static_cast<std::ptrdiff_t>(index));
        }
}

const omui::DesignStep* Steps::find(std::uint64_t id) const {
    const auto found = std::ranges::find(steps_, id, &omui::DesignStep::id);
    return found == steps_.end() ? nullptr : &*found;
}

std::expected<std::string, std::string> Steps::without(std::uint64_t id,
                                                       std::string_view current) const {
    const auto found = std::ranges::find(steps_, id, &omui::DesignStep::id);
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

}  // namespace mstudio::designer
