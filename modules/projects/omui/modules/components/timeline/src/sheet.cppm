// omui.ui.timeline:sheet — the dope sheet's behaviour.
export module omui.ui.timeline:sheet;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :dope_sheet_contract;
import :dope;

export namespace omui {

class DopeSheet : public DopeSheetContract<DopeSheet> {
public:
    static constexpr bool focusable = true;

    void mounted();
    void prop_changed(DopeSheetProp p);
    Size measure(MeasureContext& m, std::optional<float> width, std::optional<float> height, mlibs::layout::Available aw, mlibs::layout::Available ah);
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<spec::SemanticNode> virtual_items(std::string_view path) const;
    [[nodiscard]] std::optional<spec::SemanticNode> virtual_item(std::string_view path, std::string_view key) const;
    ActResult act_item(ActContext& ctx, std::string_view key, std::string_view action);

    ActResult select(ActContext& ctx, const Value& items);
    ActResult select_box(ActContext& ctx, const SelectBoxArgs& args);
    ActResult select_all(ActContext& ctx);
    ActResult deselect(ActContext& ctx);
    // Escape where nothing is chosen is for what is around it.
    [[nodiscard]] bool takes_key(std::string_view action) const { return action != "deselect" || !chosen_.empty(); }
    ActResult move_keys(ActContext& ctx, const Value& by);
    ActResult scale_keys(ActContext& ctx, const ScaleKeysArgs& args);
    ActResult nudge(ActContext& ctx, const Value& frames);
    ActResult set_rows(ActContext& ctx, const Value& rows);
    ActResult zoom(ActContext& ctx, const ZoomArgs& args);
    ActResult fit(ActContext& ctx);

    // The rows as they are now, what their value said was wrong (empty: nothing), and the keys chosen.
    [[nodiscard]] const dope::Rows& model() const noexcept { return rows_; }
    [[nodiscard]] const std::string& problem() const noexcept { return problem_; }
    [[nodiscard]] const std::vector<dope::Address>& chosen() const noexcept { return chosen_; }
    // The keys a gesture holds (S-14): the chosen ones a drag moves or scales.
    [[nodiscard]] std::vector<std::string> held_items() const;
    // A time's place across the node and back, as it was last laid out; a key's middle (none: no such key).
    [[nodiscard]] float x_of(double seconds) const noexcept;
    [[nodiscard]] double time_at(float x) const noexcept;
    [[nodiscard]] std::optional<Point> position_of(std::string_view address) const;

    // The layout, in the node's coordinates: the ruler's height, a row's, the names' width at its least (wider where a
    // row's name needs it, up to 280 and two fifths of the node).
    static constexpr float ruler = 24, row_height = 24, header = 132;

private:
    void read();
    void changed();
    [[nodiscard]] const dope::Rows& shown() const noexcept { return drag_.editing ? preview_ : rows_; }
    // Applies one edit of the rows and the keys chosen after it, gives them out (`rows`, `selected`, `edited`) and
    // answers how it is taken back (set_rows of the rows before, the choice with them).
    ActResult edited(std::string what, dope::Moved after);
    ActResult move_alone(const dope::Address& key, double seconds);
    void choose(std::vector<dope::Address> chosen);
    void write_view(double start, double end);
    // The view and the rate as they are drawn: whatever was given, ones a frame can be drawn of (0: no frames).
    [[nodiscard]] std::pair<double, double> range() const noexcept;
    [[nodiscard]] double rate() const noexcept;
    [[nodiscard]] std::optional<dope::Address> hit(Point at) const;
    [[nodiscard]] std::optional<std::size_t> row_at(float y) const noexcept;
    [[nodiscard]] spec::SemanticNode item_node(std::string_view path, const dope::Address& address) const;

    // A gesture: the chosen keys moved or scaled, a box drawn over keys to choose them.
    struct Drag {
        bool          editing = false, scaling = false, boxing = false, moved = false, additive = false;
        Point         from{}, at{};
        double        pressed = 0;  // the time under the pointer when it went down
        double        about = 0;    // a scale's fixed time: the earliest chosen key's
        std::string   item;         // the key held
        double        by = 0, factor = 1;
    };

    dope::Rows                 rows_, preview_;
    std::vector<dope::Address> chosen_, preview_chosen_;
    std::string                problem_;
    Drag                       drag_;
    std::optional<dope::Address> hovered_;  // the key under the pointer
    mutable Size               drawn_{};
    mutable float              names_width_ = header;  // as last drawn
    mutable std::vector<parts::Label> labels_, names_;  // the ruler's numbers; each row's name
};

// Registers the dope sheet with the runtime's registry, so view documents find it by its contract name, `dope_sheet`.
void register_dope_sheet();

}  // namespace omui
