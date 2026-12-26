// mstudio.project.behaviors — canvas behaviours, as a domain of the workbench.
export module mstudio.project.behaviors;

import std;
export import mstudio.project;

export namespace mstudio {

// A project's canvas behaviours (`*.behavior.xdef.ts`), the subject `behavior`, which the state machine designer draws and
// edits. The project's own application runs them; the editor does not.
[[nodiscard]] Domain behaviors();

}  // namespace mstudio
