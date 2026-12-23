// "mlibs/knob": a number of a module given to the interface to turn (D-425). The value stays written where it is:
// what `knob` gives is that value, and whoever evaluates the module is told of it.
export const knob = globalThis.__knob;
