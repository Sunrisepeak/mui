# omui.viewdoc

View documents, `*.view.xdef.json`: a view written as data, for designers, agents, components every language shares, and applications whose interface changes without a rebuild.

```cpp
auto view = omui::viewdoc::View::load_file(rt, "ui/counter.view.xdef.json");
if (!view) for (const auto& d : view.error()) std::println("{}", d.text());
view->slot("toolbar", my_toolbar());   // code fills the document's slots
view->mount(rt, "main");
view->reload(new_text);                // in place: signals keep their values
```

- **Checked** (`read`): every name against what is registered, every value against its contract, every expression. A diagnostic has a pointer, a line and a column, and a correction where one is known.
- **Run** (`View`): a document becomes the elements a builder makes, so its tree and pixels are the builder's. `if` and `for` are regions; a loop in a list is virtualised.
- **Reloaded**: checked first, so a text with errors changes nothing; signals, state, focus and animations stay.
- **Components** (`define_component`): a document with an interface is a component for every language.
- **Schema and format**: `view_schema()` and `format_document`, one canonical text.

## Agent surface

The feature `design` makes a directory's documents the subject `view` (`meng.agent.design@1`), for a generic editor and an agent alike:

```cpp
omui::viewdoc::design::Views views(directory);   // a meng::agent::Subject: serve it, or ask it
```

- **Addresses**: `<document>`, its elements by `id` as they nest, `then`/`else`, the body of a `for`, `…/signals/<name>`, `…/models/<name>`, `…/props/<name>`.
- **Observation**: the tree; each property typed by its contract; `preview` of a document or an element in any state its fixtures give (`@<state>`, `@*`), as a picture or a display list. An element only some states show is found in the one that shows it.
- **Operations**: `view.set`, `.insert`, `.remove`, `.move`, `.edit`, spliced into the author's text with comments kept; `view.check`. All reversible: `undo` gives back the bytes.
- **Causes and authority**: the kernel's; each change is the act of who asked.

An edit that would leave a document unreadable is refused at its place. A document that stops reading outside keeps its last picture and says why. Catalog: `view.ops.xdef.ts`. In depth: [docs/documents.md](../../docs/documents.md).
