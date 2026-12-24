// omui.viewdoc:instance — a view document running.
//
//     auto view = omui::viewdoc::View::load(rt, text, {.file = "counter.view.xdef.json"});
//     view->slot("toolbar", my_toolbar());
//     view->mount(rt, "main");                 // the same tree a builder makes
//     view->reload(new_text);                  // in place: signals keep their values
//
// A document becomes Elements, the view IR every builder produces: a
// constant is a property's value, an expression a reactive source (it reads
// signals, models and interface properties, and is evaluated again when they
// change), `bind` a two-way binding, `if` and `for` regions reconciled by key.
// An event runs its operations in one batch: `set` writes a signal, `verb`
// invokes one of the application's verbs, `emit` raises an event. A verb on
// an activation becomes the node's `verb` (with `verb_args`), so the action's
// effect and answer rules (S-1, S-2) hold for it as for any button.
//
// A document with an interface defines a component (`define_component`): its
// properties and events are a contract generated from the interface, so code
// in every language and other documents use it like any component.
export module omui.viewdoc:instance;

import std;
import omui.core;
import omui.view;
import omui.expr;
import :document;

export namespace omui::viewdoc {

struct LoadOptions {
    std::string file;  // for diagnostics
    // The host's signals, for the document's `"provided": true` ones.
    std::function<std::optional<Signal<Value>>(std::string_view name)> provide;
    // The services' model each of the document's models is (none: the model of its own name) — one document shown
    // twice, each with rows of its own.
    std::function<std::string(std::string_view name)> model;
    // Where it is designed (omui.viewdoc.design's subject), and what it is called there: each element shows its node of
    // that design, so who works on it is marked at it in the window it runs in. None: it is not.
    struct Designed {
        std::string subject, document;
    };
    std::optional<Designed> designed;
    // Shown away from the program that runs it (its design's picture): that program's verbs are not here, which is no news.
    bool alone = false;
};

class View {
public:
    [[nodiscard]] static std::expected<View, std::vector<Diagnostic>> load(Services& services, std::string_view json,
                                                                           LoadOptions options = {});
    [[nodiscard]] static std::expected<View, std::vector<Diagnostic>> load_file(Services& services, const std::filesystem::path& file,
                                                                                LoadOptions options = {});

    // What code puts into a slot, before or after the view is mounted.
    View& slot(std::string_view name, Element content);
    // The document's events that are not a component's (`emit` in a view).
    View& on(std::string event, std::function<void(const Value& args)> handler);
    // Every such event, with its name (a binding forwards them to its code).
    View& on_any(std::function<void(std::string_view event, const Value& args)> handler);

    // The view, to embed among other elements: it adds no node of its own,
    // and follows reloads.
    [[nodiscard]] Element element() const;
    // Mounts the root at a slot of the runtime; reload() updates it in place.
    NodeId mount(Runtime& runtime, std::string_view slot);

    // A new text for the document: checked first (nothing changes when it has
    // errors); signals of the same name and type keep their values; nodes that
    // stay keep their state, focus and animations.
    std::expected<void, std::vector<Diagnostic>> reload(std::string_view json);
    std::expected<void, std::vector<Diagnostic>> reload_file(const std::filesystem::path& file);

    // The state of the document, for code: its signals by name.
    [[nodiscard]] std::optional<Signal<Value>> signal(std::string_view name) const;
    [[nodiscard]] const Document& document() const noexcept;
    // The warnings of the last load or reload.
    [[nodiscard]] std::span<const Diagnostic> warnings() const noexcept;

    struct State;

private:
    std::shared_ptr<State> state_;
};

// A view document among other elements, read with the services of the window it stands in: what an application carries
// and fills may be placed before there is a window.
struct PlacedOptions {
    LoadOptions load;
    // What code puts into its slots, by name.
    std::vector<std::pair<std::string, Element>> slots;
    // The slots a text must have to be taken: what the program will not have left out of it.
    std::vector<std::string> needs;
    // The models there are for its loops, by name; none said: any it names, empty until something is put in it.
    std::optional<std::vector<std::string>> models;
    // Told of a text that was not taken (none: the log). What stood before it stays.
    std::function<void(const std::vector<Diagnostic>&)> refused;
};
// `document`: its text — a signal's: each new one is put in place, what it keeps keeping its state.
[[nodiscard]] Element placed(Prop<std::string> document, PlacedOptions options = {});
// What keeps a text from being taken there: it does not read, a slot it needs is not in it, a signal or a model it asks
// for is not given. Empty: nothing does.
[[nodiscard]] std::vector<Diagnostic> not_placeable(std::string_view document, const PlacedOptions& options, const Verbs* verbs = nullptr);

// Defines (or, again, redefines) the component of a document with an
// interface. A redefinition rebuilds every instance in place.
[[nodiscard]] std::expected<const ComponentType*, std::vector<Diagnostic>> define_component(std::string_view json,
                                                                                            LoadOptions options = {});
[[nodiscard]] std::expected<const ComponentType*, std::vector<Diagnostic>> define_component_file(const std::filesystem::path& file,
                                                                                                 LoadOptions options = {});

// Builds an element of a component by name, with properties and handlers,
// as a generic builder does for any registered type (a document's component
// from C++).
[[nodiscard]] Element make(std::string_view type, std::vector<std::pair<std::string, Source>> props = {},
                           std::vector<std::pair<std::string, Handler>> handlers = {}, std::string id = {});

}  // namespace omui::viewdoc
