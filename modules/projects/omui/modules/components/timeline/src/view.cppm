// omui.ui.timeline:view — the timeline editor's behaviour.
export module omui.ui.timeline:view;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import hanim.timeline;
import :timeline_editor_contract;
import :lanes;

export namespace omui {

class TimelineEditor : public TimelineEditorContract<TimelineEditor> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(TimelineEditorProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;

    ActResult seek(ActContext& ctx, const Value& frame);
    ActResult select(ActContext& ctx, const SelectArgs& args);
    ActResult move(ActContext& ctx, const MoveArgs& args);
    ActResult trim(ActContext& ctx, const TrimArgs& args);
    ActResult split(ActContext& ctx);
    ActResult remove(ActContext& ctx, const Value& ripple);
    ActResult revert(ActContext& ctx, const Value& change);

    // The timeline as it is now (after the edits), and what its document said was wrong (empty: nothing).
    [[nodiscard]] const hanim::timeline::Timeline& model() const noexcept { return model_; }
    [[nodiscard]] const std::vector<std::string>& problems() const noexcept { return problems_; }
    [[nodiscard]] std::optional<std::pair<std::size_t, std::size_t>> selection() const noexcept { return selected_; }

    // The layout, in the node's coordinates: the ruler's height, a track's, the headers' width (`tracks`' own).
    static constexpr float ruler = lanes::ruler, track_height = lanes::row_height, header = lanes::header;

private:
    void read();
    ActResult edit(std::expected<hanim::timeline::Change, hanim::timeline::EditFailure> change);
    void changed();
    // The document as `tracks` draws it, and each of its spans' track and clip.
    void show();
    [[nodiscard]] lanes::View view() const noexcept;
    [[nodiscard]] std::optional<std::size_t> span_of(std::size_t track, std::size_t clip) const noexcept;
    void set_frame(std::int64_t frame);

    hanim::timeline::Timeline                 model_;
    std::vector<std::string>           problems_;
    // The inverses of the edits made, by the id the window's history holds (S-12): each made once, then
    // replaced by its own inverse; a document read again clears them (and the window's history).
    std::map<std::int64_t, hanim::timeline::Change> kept_;
    std::int64_t                       next_ = 1;
    std::string                        last_;  // the last edit made, undone or redone
    std::optional<std::pair<std::size_t, std::size_t>> selected_;  // the chosen clip
    lanes::Model                       shown_;
    std::vector<std::pair<std::size_t, std::size_t>> clips_;  // by span: its track and its place on it
    std::optional<std::size_t>         hovered_;  // the span under the pointer
    lanes::Gesture                     gesture_;
    double                             start_ = 0;  // seconds off the left edge
    mutable lanes::Labels              labels_;
    mutable std::vector<parts::Label>  notice_;  // a document's first problem
};

}  // namespace omui
