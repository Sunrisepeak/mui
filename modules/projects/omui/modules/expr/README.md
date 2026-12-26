# omui.expr

The expression language of bindings (`view-data-files` §4,
`spec/registry/expr.toml`) evaluated: synchronously, by native code, over
openmui's values. The tree, its CEL-compatible text, printing and syntax
diagnostics are [mlibs.expr](../../../../base/expr)'s (the world plan §5.4); this
package evaluates it with the registry's functions, i18n and hanim's curves.

```cpp
auto parsed = mlibs::expr::parse("count > 0 ? format('{} left', count) : 'done'");
auto result = omui::expr::evaluate(*parsed, Value::Map{{"count", Value(3)}});   // result.value == "3 left"
mlibs::expr::Expr list = omui::expr::literal(Value(Value::List{Value(1), Value("a")}));  // [1, "a"]: a node of the tree
```

- **Diagnostics**: evaluation never throws: an error makes the value null and
  gives a diagnostic at the failing node (`mlibs::expr::locate()` adds line
  and column), with a hint where one is known (`user.email` → "test it first:
  has(….email)"; `sise(x)` → "did you mean `size`?").
- **Semantics**: CEL's, with one deliberate difference for interfaces —
  arithmetic mixing int and double is done in double. ints are 64-bit and
  their overflow, division and modulus by zero are errors; equality and
  ordering work across int and double; `&&` and `||` absorb an error on
  either side the way CEL does (`missing && false` is false).
- **Functions**: exactly the registry's (`functions()` is generated from it):
  `format`, `size`/`len` (grapheme clusters), `contains`, `startsWith`,
  `endsWith`, `lower`/`upper` (Unicode full case mapping), `trim`, `min`,
  `max`, `clamp`, `abs`, `round`/`floor`/`ceil`, `int`/`double`/`string`,
  `lookup`, `tr` (the context's catalogue), and for motion `interpolate`,
  `ease` and `spring` — the same curves and closed-form springs as
  `hanim`, so a binding and an animation agree to the bit.
- **Bounded**: a tree taller than `mlibs::expr::max_depth` (200) is refused
  before it is evaluated, so evaluation never overflows the stack.

Depends on `mlibs.expr`, `openmui.spec`, `openmui.unicode` and `hanim`.
