// The first cavern with a mistake in it, for a playtest to find: a second wall of stone past the lava, and one
// bomb — fire and water open no stone, so it cannot be finished.
import { defineWorld } from "meng/define";
import { firstCavern, legend } from "./cavern";

export default defineWorld({
  label: "the first cavern, with a second wall",
  cells: { legend, rows: firstCavern(true) },
  components: { kiln: { bombs: 1 } },
});
