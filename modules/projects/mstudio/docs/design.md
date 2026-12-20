# Meng Studio's core

Meng Studio is a foundation for editors and is itself the generic editor (D-329). Every editor is a plugin of it, the first-party ones included; a domain joins through the design service `meng.agent.design@1` and is then editable without an editor of its own. The core package `mstudio` (`src/`) holds what does not draw: the declared kinds, the plugin host, the workbench's model and its catalog. Its editors and its command draw with omui and stand on it, so an agent or a test holds a workbench headless.

## Plugins (`plugin@1`)

A plugin is a role and a tier (D-336, D-332):

| | built in (C++) | script (TypeScript) | service (a process) |
|---|---|---|---|
| domain — a design service | a domain linked in, drawn every frame | — | a third party's domain, out of process |
| view — an editor, a panel, a card, a widget | the canvas's, the timeline's drawing cores | most editors and panels; designed live by an agent | — (no face: a service's views are a script plugin's) |
| service — a tool | importers of common formats | — | importers of untrusted files, solvers, models |

Its manifest (`<name>.plugin.xdef.ts`, `definePlugin` from `mstudio/define`) names it and its version, its role and tier, the workbench interface it adapts to (`base`, `workbench@1`), the design protocol it implements or reads, its catalogs, a script's entry, its contributions (editors and the kinds they open, panels and their place, cards, widgets for a property type, importers, exporters, typed settings), when it is activated (a kind opened, an operation asked, a domain declared), the plugins it requires with a version range (`^0.1`, `1.2.3`, `*`) and the effects it may have (openas's). A manifest is read whole; every problem is said at its JSON pointer, line and column, a mistyped field with the nearest one. What roles and tiers allow is checked there: a service has no face, a view has one, a domain names its protocol.

## The workbench's layout (`workbench@1`)

A layout is data (D-330): windows, each a tree of splits (a row or a column, a share for each child), tab groups and areas; an area is an editor of a type with its state, and its id is stable wherever it is placed. The canvas is the home: cards, each an editor of a type placed in the canvas's space, and the view (where it looks, at what zoom). A project has one (`<name>.workbench.xdef.ts`, `defineWorkbench`) and a person's is laid over it: the members the person states replace the project's, and states are laid over areas and cards by id. A layout written back is read the same, byte for byte; its areas' and cards' editors are checked against the editor types known, a disabled plugin's named.

The kind is `workbench`, versioned with the workbench's interface: `layout` is a showcase's kind, and one kind has one owner.

## The plugin host

`PluginHost` finds plugins (a directory of them, each a directory with its manifest; or built in, by their manifest and the code that makes them), enables them and activates them by events: a kind of data opened (a kind it names, or one its editors open), an operation asked (exact, `prefix.*`), a domain declared; a plugin no event names is activated when it is enabled. Enabling checks it against this host: its workbench interface (`workbench@2` here is refused, saying to use a version made for `workbench@1`), each requirement present at a version it admits, no circle of requirements, and its tier (a service, a process of its own, is not served in 0.1.0; a built-in one needs a program that links it). Disabling a plugin disables those that require it; deactivating one deactivates those that require it first. Plugins never call each other: they work together through operations. What happens to a plugin — enabled, activated, deactivated, disabled, refused, failed, reloaded — is told, with the hash of its code (its manifest, entry and catalogs as found), for the book of facts.

A script plugin runs in a QuickJS context of its own with the language alone: no files, network, processes, clock or randomness, its imports `mstudio/plugin` and its own files; each evaluation and call is bounded in memory, stack and time. It defines its operations (`operation(name, handler)`) and asks the workbench through `request`, which the host answers through the plugin's session, decided like any other request. It serves what its catalog declares and its code defines — one declared and not defined, or defined and not declared, fails its activation — and each operation's effect is within the effects its manifest declares: a plugin does no more than it says. Reloaded, it is read again and served at once.

## Tests

`mcpp test -p mstudio`: the design's example manifest and layout read from their declarations; every problem at its place; roles and tiers; version ranges; a layout written and read back the same; a person's laid over a project's; plugins found, a bad one said; a built-in plugin's life; a script plugin activated by its operation, asking the workbench through the host; an effect beyond its manifest refused; requirements and a circle; a sandbox escape and a loop that does not end; a reload served at once.
