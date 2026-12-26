// The first and the last words of the film, and the bar they are about: a line that opens to a bar, and closes to one.
import { animation, parallel, sequence, wait } from "hanim";

const NIGHT = "#17131f", BAR = "#2d2857", EDGE = "#6f69b8", INK = "#f4f1ff", QUIET = "#a9a4cc";
const line = (id: string, text: string, at: [number, number], size: number, fill: string) => ({ id, shape: { text: { text, size } }, fill, at });
const people = [["ada", "#7c3aed"], ["bo", "#d97706"], ["kit", "#e11d48"]] as const;
const bar = { id: "bar", shape: { rect: { size: [1280, 64], radius: 12 } }, fill: BAR, stroke: { color: EDGE, width: 1 }, at: [960, 470] as [number, number] };
const dots = people.map(([id, fill], index) => ({ id, shape: { circle: 11 }, fill, at: [1492 + 34 * index, 470] as [number, number] }));

/** When each of the three arrives. */
export const arrive = people.map((_, index) => 1 + 0.16 * index);
export const opens = animation({
  size: [1920, 1080],
  background: NIGHT,
  objects: [bar, line("title", "A status bar", [960, 470], 30, INK), line("how", "designed by three agents, in the window it is a part of", [960, 570], 28, QUIET), ...dots],
  program: parallel(
    { do: "unfold_in", object: "bar", duration: 0.9 },
    sequence(wait(0.45), { do: "fade_in", object: "title", duration: 0.5 }),
    ...people.map(([id], index) => sequence(wait(arrive[index]), { do: "pop_in", object: id, duration: 0.45 })),
    sequence(wait(1.5), { do: "fade_in", object: "how", duration: 0.6 }),
    wait(3.6),
  ),
});
export const closes = animation({
  size: [1920, 1080],
  background: NIGHT,
  objects: [line("record", "thirteen changes; the window stayed open throughout", [960, 520], 30, INK), line("with", "every frame drawn again from the record, by Meng Studio", [960, 576], 22, QUIET)],
  program: parallel(
    { do: "fade_in", object: "record", duration: 0.6 },
    sequence(wait(0.5), { do: "fade_in", object: "with", duration: 0.6 }),
    sequence(wait(3), parallel({ do: "fade_out", object: "record", duration: 0.6 }, { do: "fade_out", object: "with", duration: 0.6 })),
  ),
});
