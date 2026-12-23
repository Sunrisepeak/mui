// omui.ui.timeline:clips — `tracks`: rows of clips over time as data (rows, spans, markers, others), a view of it,
// and what a hand or an agent did with it told as events. It changes no document.
export module omui.ui.timeline:clips;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :tracks_contract;
import :lanes;

export namespace omui {

class Tracks : public TracksContract<Tracks> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(TracksProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);
    // The spans a gesture holds (S-14): the one pressed and those that move with it.
    [[nodiscard]] std::vector<std::string> held_items() const;

    ActResult select(ActContext& ctx, const Value& items);
    ActResult move_spans(ActContext& ctx, const MoveSpansArgs& args);
    ActResult nudge(ActContext& ctx, const Value& frames);
    ActResult begin_span(ActContext& ctx, const BeginSpanArgs& args);
    ActResult end_span(ActContext& ctx, const EndSpanArgs& args);
    ActResult stretch_span(ActContext& ctx, const StretchSpanArgs& args);
    ActResult split_spans(ActContext& ctx, const Value& time);
    ActResult remove_spans(ActContext& ctx, const Value& close);
    ActResult seek_to(ActContext& ctx, const Value& time);
    ActResult scale_view(ActContext& ctx, const ScaleViewArgs& args);
    ActResult fit_view(ActContext& ctx);

    // What is drawn, what of its data was wrong (empty: nothing), and a span's box in the node's coordinates.
    [[nodiscard]] const lanes::Model& model() const noexcept { return model_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    [[nodiscard]] std::optional<Rect> box_of(std::string_view id) const;
    [[nodiscard]] float x_of(double seconds) const noexcept { return lanes::x_of(view(), seconds); }

private:
    // What a span may have done to it beside the pointer's drags.
    struct Allowed {
        bool splits = false, removes = false, closes = false;
    };

    [[nodiscard]] lanes::View view() const noexcept;
    [[nodiscard]] lanes::View whole() const noexcept;  // every span and marker in the width there is
    void read();
    void read_others();
    void changed();
    void seek(double time);
    void write_view(double start, double zoom);
    void choose(std::vector<std::size_t> spans);
    [[nodiscard]] Value ids_of(std::span<const std::size_t> spans) const;
    [[nodiscard]] std::optional<std::size_t> span_named(std::string_view id) const noexcept;
    [[nodiscard]] std::optional<std::size_t> span_keyed(std::string_view key) const noexcept;
    [[nodiscard]] spec::SemanticNode item_node(std::string_view path, std::size_t span) const;
    // Spans moved as a gesture or an action leaves them.
    ActResult tell_moved(const lanes::Gesture& done);
    ActResult move(std::span<const std::size_t> spans, double by, const std::string& row);
    ActResult cut(std::span<const std::size_t> spans, double at);
    ActResult take(std::span<const std::size_t> spans, bool closing);
    ActResult tell_edge(lanes::Grip grip, bool stretch, std::size_t span, double time);

    lanes::Model                model_;
    std::vector<Allowed>        allowed_;  // by span
    std::vector<std::size_t>    chosen_;
    std::string                 problem_;
    lanes::Gesture              gesture_;
    std::optional<std::size_t>  hovered_;
    mutable lanes::Labels       labels_;
    mutable Size                size_{};
};

void register_tracks();

}  // namespace omui
