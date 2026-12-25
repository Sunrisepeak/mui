# omui.accessibility

The semantic tree served to the platform's assistive technology: a screen reader, a magnifier or voice control reads the tree agents and tests read, and asks for its actions.

| Platform | Service | Through |
|---|---|---|
| Windows x86_64 | UI Automation | AccessKit's subclassing adapter on the window's HWND |
| macOS arm64 | NSAccessibility | AccessKit's subclassing adapter on the NSWindow's content view |
| Linux x86_64 | AT-SPI (D-Bus) | AccessKit's unix adapter |
| elsewhere | none | the mapping alone; `available()` is false |

- **The mapping** (`describe`): a node's role by the specification's column, its name, value, range and states, its actions under AccessKit's names where it has them.
- **Text**: a field says its text as laid out, line by line, with the caret and the selection; a reader follows them, moves them and writes.
- **The mirror** (`Mirror`): the tree as the platform was last told it. A frame tells what changed; a scroll is one node.
- **Requests** come from the platform's threads, wait in the mirror and are performed between frames (`serve`) as the person's own input. One for an action the node does not have is refused.

This package is the mapping and the slot a service is installed at (`Service`, `install`, `Adapter`). The services are [`omui.accessibility.bridge`](bridge), which `omui.sdk` installs before a window is made; a program that installs none carries no AccessKit, and `Adapter::attach` is refused with its way out.

Tested: the mapping and the mirror on every platform; on Linux, `omui-devtools check atspi` reads and operates two examples as a screen reader does. The services of other platforms are unverified on machines ([docs/status.md](../../docs/status.md)). In depth: [docs/agent.md](../../docs/agent.md#assistive-technology).
