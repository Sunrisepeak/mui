# omui.ui.timeline

The timeline every editor shares, as components.

```cpp
import omui.ui.timeline;

Element edit = timeline_editor({.id = "edit", .document = text, .frame = playhead, .zoom = 120});
edit.on("edited", [](const Value& v) { save(v.get("document")->as_string()); });
```

| Component | What it does |
|---|---|
| `tracks` | Clips over time from data; tells what was done and changes no document |
| `timeline_editor` | Shows and edits an [`hanim.timeline`](../../../../hanim/src/timeline) document |
| `dope_sheet` | Keys over time on rows: moved, scaled, chosen |

- One gesture is one event and one entry of the history, taken back to the byte.
- A drag snaps to frames, ends, markers and the playhead; Ctrl held leaves it free.
- An agent has the same actions (`seek`, `select`, `move`, `trim`, `split`, `remove`, `move_keys` …) and reads the timeline as data; a screen reader steps an item a frame at a time.
- A document that does not read says where.

Its tests hold a scroll over 200 spans and 5,000 markers within 2 ms a frame. In depth: [docs/editing.md](../../../docs/editing.md#the-timeline).
