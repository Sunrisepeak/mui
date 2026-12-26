// omui.expr — the expression language of bindings (view-data-files §4), evaluated.
//
// The tree, its text, printing and diagnostics are mlibs.expr's (the world plan §5.4); here it is evaluated
// over openmui's values with the registry's functions (registry/expr.json), i18n and hanim's curves.
//
//     auto parsed = mlibs::expr::parse("count > 0 ? format('{} left', count) : 'done'");
//     auto result = omui::expr::evaluate(*parsed, Value::Map{{"count", Value(3)}});   // result.value == "3 left"
export module omui.expr;

export import openmui.spec;
export import mlibs.expr;
export import :eval;
