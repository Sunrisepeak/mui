// "mlibs/knob": a number of a module given to the interface to turn (D-425).
/**
 * `value` itself, shown in the workbench as a slider under `name` (one per name in a file). Turning it rewrites the
 * number where it is written, so write it as a number, not as a calculation.
 */
export function knob(name: string, value: number, options?: { min?: number; max?: number; step?: number }): number;
