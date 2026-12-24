// omui.ui.base:reviewing — a design reviewed on a picture held still (D-482): the person presses an element, frames a
// part of one or draws on it, says what should change, asks about it or wants it kept, and hands all of it over at once.
// The layer over the window only gathers what the kernel keeps: each mark is an annotation at its node's address, its
// box and lines in fractions of the node's own (meng.agent:annotations), so it stays at the node however the design goes
// on, and an agent finds it without a picture. Nothing of it is part of the design, and nobody's work waits for it.
export module omui.ui.base:reviewing;

import std;
import omui.core;
import omui.view;
import :parts;

export namespace omui {

// What the layer asks of the window it is over.
struct ReviewTools {
    // A request as the person's: its data, or why it was not done.
    std::function<std::expected<Value, std::string>(std::string_view request)> ask;
    // The picture is held still under the marks (Services::hold_still), the application going on: these nodes (paths, or their ends) stay
    // live over it — the window's bar —, and these are left out meanwhile (the marks of who is at work).
    std::vector<std::string> live, hidden;
    // The source line that built an element (`app/bar.ts:58`); none: not known.
    std::function<std::string(NodeId element)> built_at;
    std::string subject = "ui";  // whose nodes are marked, where they show no place of a domain's (Element::places)
};

// The layer: there while `reviewing` is on; handed over or left, it turns that off. It fills what it is placed in.
[[nodiscard]] Element review_layer(std::string id, Signal<bool> reviewing, ReviewTools tools);

// One mark as it stands on the layer, in window coordinates.
struct ReviewMark {
    std::uint64_t                   id = 0;  // the annotation's; 0: not put down yet
    std::string                     subject; // whose place it is at; "": the layer's own (ReviewTools::subject)
    std::string                     at;      // its node, or the place of a domain's
    std::vector<std::string>        with;    // the other nodes it is about
    Rect                            node;    // its node's box as it was marked
    std::optional<Rect>             part;    // of it; none: the node itself
    std::vector<std::vector<Point>> ink;     // lines drawn
    std::string                     words;
    std::map<std::string, std::string> puts;          // a property of the node to the value it should have (JSON)
    std::string                     asks = "change";  // change, question, keep
    std::string                     source;           // where code works it out, as `props` says it: `file:line`
    std::string                     kept;             // the request it was last put down by

    // Whether there is anything to hand over: an element alone, with not a word, is none yet.
    [[nodiscard]] bool says() const noexcept { return !words.empty() || !ink.empty() || !puts.empty() || asks == "keep"; }
};
// The request that puts it down, or says it again once it has an id.
[[nodiscard]] std::string review_request(const ReviewMark& mark, std::string_view subject, Size window, float scale, std::string_view source);

class ReviewLayer {
public:
    static constexpr std::string_view name = "review_layer";
    static constexpr bool             focusable = true;
    static constexpr std::string_view cursor = "crosshair";

    // Given once, before it mounts.
    ReviewTools  tools;
    Signal<bool> reviewing;

    void mount(Services& services, NodeId node);
    void laid_out();
    void style(const Theme& theme, mlibs::layout::Style& s) const;
    void paint(PaintContext& ctx) const;
    bool on_event(EventContext& ctx, const InputEvent& e);
    [[nodiscard]] bool hits(Point local, Size size) const;
    void semantics(SemanticsContext& ctx, spec::SemanticNode& node) const;
    [[nodiscard]] std::vector<Element> compose();

    [[nodiscard]] std::span<const ReviewMark> marks() const noexcept { return marks_; }

private:
    // The window as it is looked at: the picture held still, once there is one, else as it is.
    [[nodiscard]] bool                there(NodeId node) const;
    [[nodiscard]] Rect                box_of(NodeId node) const;
    [[nodiscard]] std::string         path_of(NodeId node) const;
    [[nodiscard]] NodeId              around_of(NodeId node) const;  // the node it is in
    [[nodiscard]] std::vector<NodeId> inside_of(NodeId node) const;
    [[nodiscard]] NodeId              found(std::string_view path) const;
    [[nodiscard]] const StillPlace*   stood(NodeId node) const;
    [[nodiscard]] Point origin() const;            // of the layer, in the window
    // The picture may be looked at nearer: marks and elements are kept in its own coordinates (the window's as it was held).
    [[nodiscard]] Rect  shown(const Rect& in_picture) const;   // where it is in the window
    [[nodiscard]] Point pointed(Point window) const;           // what of the picture is there
    void  look(double nearer, Point at, Point by);             // about a point of the window; moved by so much
    // What is marked: an element of the window, or what of a domain's it shows there (its subject and address).
    struct Spot {
        NodeId      node;
        std::string subject, at;
        Rect        box;
        explicit operator bool() const noexcept { return !at.empty(); }
        friend bool operator==(const Spot& one, const Spot& other) { return one.subject == other.subject && one.at == other.at; }
    };
    [[nodiscard]] std::vector<DomainPlace> places_of(NodeId node) const;
    [[nodiscard]] Spot spot_of(NodeId element) const;
    // The place at `node`, or at one it is in, that has all of `box`: the smallest; else the element itself.
    [[nodiscard]] Spot within(NodeId node, const Rect& box) const;
    [[nodiscard]] Spot under(Point at) const;         // what is there: a domain's place, else the nearest element with a name of its own
    [[nodiscard]] std::optional<Rect> stands(std::string_view subject, std::string_view at) const;  // where a mark's place is
    [[nodiscard]] NodeId named(NodeId node) const;
    [[nodiscard]] bool   ours(NodeId node) const;    // of the layer
    [[nodiscard]] Spot around(const Rect& box) const;  // the smallest that holds a box
    void  press(const Spot& on, bool also);
    void  frame(const Rect& window);
    void  line(std::vector<Point> points);
    ReviewMark& begin(const Spot& on);
    void  choose(std::optional<std::size_t> mark);
    void  keep(std::size_t mark);     // put down, or said again
    void  keep_soon();                // the chosen one, once what is written rests
    void  take_up();                  // a review left before: its marks again
    void  drop(std::size_t mark);
    void  hand_over();
    void  leave();
    void  walk(Key key);
    void  offer();                    // the chosen one's properties that can be given another value
    [[nodiscard]] Element strip();
    [[nodiscard]] Element bubble(std::size_t mark);
    [[nodiscard]] Element puts_row(std::size_t mark);

    Services*                  services_ = nullptr;
    NodeId                     node_{};
    std::vector<ReviewMark>    marks_;
    std::optional<std::size_t> chosen_;
    Spot                       hovered_;
    std::optional<Point>       from_;       // where a press began
    std::vector<Point>         drawn_;      // the line under way
    std::optional<Rect>        framed_;     // the box under way
    Signal<bool>               pen_ = signal(false);
    Signal<std::int64_t>       count_ = signal(std::int64_t{0});
    Signal<std::string>        refused_ = signal("");
    std::string                whole_;      // what is said of the whole
    // A property of the chosen element: its value (JSON), and whether that is words.
    struct Offered {
        std::string property, value;
        bool words = false;
    };
    std::vector<Offered>       offered_;
    std::string                puts_at_;    // the one its field is of
    bool                       begun_ = false, taken_up_ = false, writes_ = false;  // … its words' box to be focused
    double                     near_ = 1;   // how near the picture is looked at, and where its origin is
    Point                      at_{};
    std::uint64_t              written_ = 0;  // how often something was written
    std::shared_ptr<int>       alive_ = std::make_shared<int>(0);
    mutable bool               asking_ = false;  // what lies beneath is asked for: the layer is not there
};

}  // namespace omui
