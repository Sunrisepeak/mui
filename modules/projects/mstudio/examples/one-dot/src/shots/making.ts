// The first and the last words of the making.
import { animation, parallel, sequence, wait } from "hanim";

const EMBER = "#ffb27a", INK = "#f4f1ff", QUIET = "#9aa4d6", NIGHT = "#05060f";
const line = (id: string, text: string, at: [number, number], size: number, fill: string) => ({ id, shape: { text: { text, size } }, fill, at });

/** Where the dot belongs: the title lacks it until it lands. */
const stop: [number, number] = [1122, 528];
/** When it lands. */
export const landed = 1.5;
export const opens = animation({
  size: [1920, 1080],
  background: NIGHT,
  objects: [
    line("title", "One Dot", [950, 500], 84, INK),
    line("how", "finished by three agents at one canvas", [960, 600], 28, QUIET),
    { id: "ring", shape: { circle: 9 }, stroke: { color: EMBER, width: 1 }, at: stop, hidden: true },
    { id: "dot", shape: { circle: 8 }, fill: EMBER, at: [stop[0], -20] },
  ],
  program: parallel(
    { do: "fade_in", object: "title", duration: 0.8 },
    sequence(wait(0.7), { do: "move_to", object: "dot", to: stop, duration: landed - 0.7, ease: "in_quad" }),
    sequence(wait(landed), parallel({ do: "fade_in", object: "ring", duration: 0.05 }, { do: "scale_to", object: "ring", to: 9, duration: 0.9, ease: "out_cubic" }, sequence(wait(0.15), { do: "fade_out", object: "ring", duration: 0.7 }))),
    sequence(wait(landed + 0.3), { do: "fade_in", object: "how", duration: 0.6 }),
    wait(3.8),
  ),
});
export const closes = animation({
  size: [1920, 1080],
  background: NIGHT,
  objects: [line("record", "every frame of their work was drawn again from its record", [960, 528], 30, INK), line("with", "Meng Studio", [960, 584], 22, QUIET)],
  program: parallel({ do: "fade_in", object: "record", duration: 0.6 }, sequence(wait(0.4), { do: "fade_in", object: "with", duration: 0.6 }), sequence(wait(2.6), parallel({ do: "fade_out", object: "record", duration: 0.6 }, { do: "fade_out", object: "with", duration: 0.6 }))),
});
