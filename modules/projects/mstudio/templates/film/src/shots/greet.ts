// The word comes in, a letter after another.
import { animation, sequence, wait } from "hanim";

export const greet = animation({
  size: [1280, 720],
  background: ["#141a33", "#070912"],
  objects: [{ id: "word", shape: { text: { text: "{{name}}", size: 132, weight: 700, split: "letters" } }, at: [640, 360], fill: "#ffffff" }],
  program: sequence(
    { do: "rise_in", object: "word", distance: 40, duration: 0.7, each: 0.06 },
    wait(1),
  ),
});
