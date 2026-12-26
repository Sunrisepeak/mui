// What Meng Studio adds to the films of "meng/video": a stretch of recorded work as a shot, or as a film's frames —
//
//     cut: [{ animation: title }, { work: "making/bench.timeline.xdef.json", start: 12, seconds: 6, with: { theme: "dark" } }]
//
// The work is a record (`.mstudio/work/<when>.requests.jsonl`), a list (`<name>.requests.xdef.ts`) or a cut of one
// (`<name>.timeline.xdef.json`), named as the film names its other files (from the project in a module, beside a data
// file); `mstudio render` draws it as `mstudio work film` does, on a copy of the project.
import "meng/video";

declare module "meng/video" {
    /** How the work is shown: what is left out is as `mstudio work film` has it. */
    interface WorkLook {
        /** The window, in its own points: a cut's own, else 1152 wide in the film's shape. Its pictures are the film's size. */
        size?: [number, number];
        /** Pixels a point, 0.5 to 4: with no `size`, the window is the film's size over it. */
        scale?: number;
        theme?: "light" | "dark";
        /** A language's tag (en; zh-Hans). */
        language?: string;
        /** How much of what participants do is shown (full). */
        shown?: "full" | "pointer" | "marks" | "off";
        /** How fast their motions are, 0.25 to 4 (1). */
        pace?: number;
    }
    interface FilmSources {
        work: { from: string; with?: WorkLook };
    }
}
