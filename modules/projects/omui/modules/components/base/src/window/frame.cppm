// omui.ui.window:frame — the components.
//
// window_frame lays its content out inside its own padding — the shadow's
// reach, and the title bar above — and composes its buttons (caption_button
// nodes, operated as any button: by pointer, keys and agents) over the title
// bar. With an application's bar (`bar`) the bar is its first child, in flow
// where the title bar is; the frame tells what room the buttons take
// (window().bar_room). It follows the window's signals: a maximized, tiled or
// fullscreen window has no shadow and no corners, nor has one that shows
// nothing behind it, an inactive one a muted title, a native one no frame at
// all.
export module omui.ui.window:frame;

import std;
import omui.core;
import omui.view;
import mrender.vector;
import omui.ui.base;
import :window_frame_contract;
import :caption_button_contract;

export namespace omui {

class WindowFrame : public WindowFrameContract<WindowFrame> {
public:
    void mounted();
    void prop_changed(WindowFrameProp p);
    void restyle();

    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    std::vector<Element> compose();
    bool on_event(EventContext& ctx, const InputEvent& e);
    [[nodiscard]] std::optional<WindowArea> window_area(Point local, Size size) const;

    void laid_out();
    ActResult minimize(ActContext& ctx);
    ActResult toggle_maximize(ActContext& ctx);
    ActResult close(ActContext& ctx);

    // Whether the frame is drawn (the window is framework-drawn), and how
    // far in its edge is from the node's: the shadow's reach, none when the
    // window fills its screen.
    [[nodiscard]] bool drawn() const;
    [[nodiscard]] float inset() const;
    // The title bar, in the node's coordinates (empty when not drawn).
    [[nodiscard]] Rect title_bar() const;
    // What a frame with these properties keeps around the application, as
    // the window is now: the shadow's reach (none when the window is
    // maximized, tiled or fullscreen, shows nothing behind it, or the system
    // draws its edge), and the title bar above. A frame with a bar in a native
    // window keeps the bar's row.
    [[nodiscard]] static Insets content_insets(const WindowFrameProps& props);
    // Whether the frame's corners are square: the window fills its screen or a side of it, the system draws them, or the
    // window shows nothing behind it.
    [[nodiscard]] static bool square();

private:
    // How far in from the window's edge the frame begins.
    [[nodiscard]] static float shadow_reach(const WindowFrameProps& props);
    [[nodiscard]] bool buttons_at_start() const;
    [[nodiscard]] bool traffic() const;
    [[nodiscard]] bool has_buttons() const;
    [[nodiscard]] bool titled() const;         // whether a title bar shows: the drawn frame's, or the system's with a bar
    [[nodiscard]] float buttons_room() const;  // what the window's buttons take of the end they are on
    // Tells the window what the buttons take at each end, and its host where the frame begins.
    void tell_window();
    ActResult run(std::string_view verb, Value args = {});

    Watch                 watch_;
    mutable parts::Label  title_;
    mutable double active_ = 0;
    Size                  size_{};
};

class CaptionButton : public CaptionButtonContract<CaptionButton> {
public:
    void mounted();
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    void paint_over(PaintContext& ctx) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    void laid_out();
    ActResult activate(ActContext& ctx);

    // The verb it invokes.
    [[nodiscard]] std::string_view verb() const noexcept;

private:
    mutable double hover_ = 0;
};

// The application's bar as a window_frame with `bar` takes it: a row of the
// title bar's height, `height`, that the bar fills, rounded as the frame's top
// corners (`radius`).
[[nodiscard]] Element window_bar(View bar, double height, double radius);

// window_frame with the application's bar in the title bar's place (design §8).
[[nodiscard]] Element window_frame(WindowFrameOptions options, View bar, std::vector<Element> content,
                                   std::source_location where = std::source_location::current());

// The framework's frame around an application (D-75): window_frame mounted
// beneath `slot`'s view, as the slot `window`, and the view kept inside it
// as the window changes (its state, framework-drawn or not). Dropping it
// takes the frame away. With a bar, the bar is the frame's: the slot
// `window`, above the view, in a native window as well.
class FramedWindow {
public:
    FramedWindow(Runtime& runtime, WindowFrameOptions options, std::string slot = "main");
    FramedWindow(Runtime& runtime, WindowFrameOptions options, View bar, std::string slot = "main");
    ~FramedWindow();
    FramedWindow(const FramedWindow&) = delete;
    FramedWindow& operator=(const FramedWindow&) = delete;

private:
    void mount(Runtime& runtime, WindowFrameOptions options, std::optional<View> bar);

    Runtime*         runtime_ = nullptr;
    std::string      slot_;
    WindowFrameProps props_;
    Watch            watch_;
};

// Registers window_frame and caption_button by name, and their texts in
// English and Chinese (simplified and traditional).
void register_window_components();

}  // namespace omui
