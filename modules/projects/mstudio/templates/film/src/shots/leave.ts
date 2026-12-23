// A dot takes its place.
import { animation, parallel, sequence, wait } from "hanim";

export const leave = animation({
  size: [1280, 720],
  background: ["#141a33", "#070912"],
  objects: [{ id: "dot", shape: { circle: 36 }, at: [640, 120], fill: "#ff8a3d" }],
  program: sequence(
    { do: "move_to", object: "dot", to: [640, 360], duration: 0.7, ease: "in_cubic" },
    parallel({ do: "scale_to", object: "dot", to: [1.25, 0.8], duration: 0.08 }, wait(0.08)),
    { do: "scale_to", object: "dot", to: 1, duration: 0.5, ease: "out_back" },
    wait(0.8),
  ),
});
