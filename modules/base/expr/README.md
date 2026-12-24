# mlibs.expr

The expression language's one tree (D-389; [the world plan](../../../.agents/docs/2026-12-21-meng-world-design.md) §5.4): its CEL-compatible text, its nodes and the combinators that build them, printing that parses back to the same tree, and diagnostics that say where, what and how to fix it. Its readers evaluate it each their own way: [omui.expr](../../projects/omui/modules/expr) over openmui's values for interface bindings; meng.matter lowered to fixed point for a law's `when`.

```cpp
using namespace mlibs::expr;
auto parsed = parse("count > 0 ? format('{} left', count) : 'done'");
Expr same = select(ref("count") > 0, fmt("{} left", ref("count")), "done");
same.same(*parsed);   // true
same.text();          // count > 0 ? format("{} left", count) : "done"
same.references();    // {"count"}
```

- **Text**: CEL's literals (ints, hex, `u` suffix, doubles, strings in four quotings with every escape, raw strings, lists, maps), names, member access, indexing, `has(a.b)`, calls in both forms (`size(x)`, `x.size()`), `- ! * / % + - < <= > >= == != in && || ?:` with CEL's precedence. A conditional is also accepted in the middle branch (`a ? b ? c : d : e`).
- **Nodes**: a literal is a scalar (`Scalar`: null, a boolean, a 64-bit integer, a double, a string); a list and a map are nodes whose arguments are their items. Each node keeps the byte offset it was read at and the height of its subtree.
- **Printing**: `text()` is CEL that parses back to the same tree; the round trip is fuzzed with random well-formed and random malformed input.
- **Diagnostics**: syntax errors carry line, column and a fix (`count = 3` → "compare with `==`"; `a and b` → "CEL writes && for and"); `locate()` gives an evaluator's diagnostic its line and column.
- **Bounded**: no tree is taller than `max_depth` (200) — parentheses, prefix operators and long chains alike — so parsing, printing and comparing never overflow the stack; a tree built in code is checked by its reader before it is evaluated.
- **Programs**: `Program::compile(fields, writes)` types a list of writes — a field of a structure set to an expression of its fields, all read before any is written — against the structure's fields (name, kind, offset), and `run(values, stride)` runs it over a batch in place with no allocation; a field named with a dot (`crate.y`, a record of records flattened) is read as written. Integers are 64-bit and wrap, `/` of integers is a quotient toward zero and a division by 0 is 0, anything with a double is a double, a write saturates to its field's kind; functions are min, max, clamp, abs, floor, ceil, round, sqrt, int, double. What could differ between machines (`sin`, a string) is refused at compile time with a way out; `cost()` and `depth()` are known before it runs.

Depends on `mlibs.utils` (a refused name's nearest).

```sh
mcpp test -p mlibs.expr
```
