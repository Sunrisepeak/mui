# src/semantic

The semantic tree of a running interface, as agents, tests and assistive technology read it (`import omui.semantic;`, a feature of `omui.core`, on by default).

- **Snapshots** of the tree or a subtree, paged; **changes** since the last call; **queries** by id, role, name, state, value and place.
- **Actions** by id under the runtime's rules, **transactions**, **conditions** to wait for, and the specification's checks over every node.
- **HTML**: the tree as static HTML, with or without the look the frame gave it.
- **Sessions**: a run recorded with its input and actions, and replayed on a fresh runtime.

In depth: [docs/view.md](../../docs/view.md#the-semantic-tree).
