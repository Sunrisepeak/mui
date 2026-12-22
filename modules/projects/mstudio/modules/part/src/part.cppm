// mstudio.part — parts designed in Meng Studio (D-417): the subject `part` over a project's `part@1` files.
//
//     mstudio::part::Parts parts(project);
//     meng::agent::SubjectSession session({&parts});
//     // → {"op":"part.make","part":"plate","thickness":6}
//     // → {"op":"part.draw","part":"plate","shape":"rectangle","at":[0,0],"size":[120,80]}
//     // → {"op":"part.draw","part":"plate","shape":"disc","at":[[10,10],[110,10]],"radius":4,"how":"subtract"}
//     // → {"op":"part.measure","part":"plate","face":"hole-1","to":"hole-2"}
export module mstudio.part;

export import mlibs.shape;
export import :catalog;
export import :document;
export import :service;
