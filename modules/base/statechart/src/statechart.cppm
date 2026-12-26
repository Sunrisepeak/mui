// mlibs.statechart — state machines as a kernel no domain owns (D-358).
//
//   :chart      the structure: states in a tree (compound, parallel, atomic), typed inputs, events, transitions with
//               a condition over the inputs and a dwell; built and checked once
//   :run        a chart running: its configuration, its inputs, when each state was entered; writes at its present,
//               dwells taken at their own instants; nothing allocates once it is made
//   :recording  a run's input timeline: changes at their instants, checkpoints, any kept instant reached again
//               exactly, a retention that folds the old into one checkpoint
export module mlibs.statechart;

export import :chart;
export import :run;
export import :recording;
