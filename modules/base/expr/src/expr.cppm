// mlibs.expr — the expression language's one tree (the world plan §5.4; D-389): its text (CEL-compatible), its
// nodes and the combinators that build them, its printing (text that parses back to the same tree) and its
// diagnostics (where, what, and how to fix it). A literal is a scalar; a list and a map are nodes. How a tree is
// evaluated is its reader's: omui.expr over openmui's values for bindings, meng.matter lowered to fixed point, and
// here a typed program run over a structure's values in batches (a game's systems).
//
//     using namespace mlibs::expr;
//     auto parsed = parse("count > 0 ? format('{} left', count) : 'done'");
//     Expr same = select(ref("count") > 0, fmt("{} left", ref("count")), "done");
//     same.same(*parsed);   // true
//     same.text();          // count > 0 ? format("{} left", count) : "done"
export module mlibs.expr;

export import :ast;
export import :parse;
export import :program;  // the tree in batches: typed, bounded, the same on every machine
