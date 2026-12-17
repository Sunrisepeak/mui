// mstudio.designer — Live Design's designer (D-149, D-151; Meng Studio's, D-294): what an
// application in development mode is designed with. A program that links it
// has the design.* verbs (Live Design's catalog), the design's history beside
// the application (.omui/design/), previews and variants in stand-ins and the
// timeline; a release links none (D-149: the designer is left out at build
// time). Its history is the agent kernel's store (mlibs::agent::History, kept
// beside the application): `mstudio design sync` reads it.
export module mstudio.designer;

export import :history_verbs;
export import :view_sources;
export import :catalog;  // Live Design's catalog (design.ops.xdef.ts): the design.* verbs as declared
