# gongfu.data

Characters and rules as files: `*.fighter.gongfu.toml` and `*.system.gongfu.toml`, read with every problem reported at its line and column. Moves are written in numpad notation (`236P`, `[4]6P`, `2LK`, `LP+LK`).

```cpp
import gongfu.data;

auto fighter = gongfu::data::read_fighter(text, "kata.fighter.gongfu.toml", boxes, "kata.boxes.gongfu.toml");
```

## Edges

The data is read, never changed while running. Reading answers a checked fighter or the list of problems. How the files are carried in a program is [gongfu.rules](../rules)'.

More: [framework](../../docs/framework.md).
