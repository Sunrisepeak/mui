// Something is not saved, a plugin does not run, a job is under way.
import { defineFixture } from "omui/viewdoc";

export default defineFixture({
  width: 1280,
  height: 40,
  theme: ["neutral_bar", "compact"],
  signals: {
    room: { start: 38, end: 0 },
    project: { title: "One Dot", kept: "3 files are not saved", tone: "warning", shared: "" },
    now: { who: "agent:ada", name: "ada", number: 1, words: "Light the ridge from the left", mine: false, seconds: 4 },
    busy: true,
    steps: { back: "Move the camera", again: "" },
    keys: { find: "Ctrl+K", save: "Ctrl+S", undo: "Ctrl+Z", redo: "Ctrl+Shift+Z" },
    status: {
      branch: "main",
      plugins: { active: 11, failed: 1 },
      jobs: [{ name: "render", state: "running", seconds: 38 }],
      window: { frames: { moving: true, rate: 47, low: 21, work_ms: 18.2, missed: 9, line: "M0 20L10 18L20 22L30 20L40 19L50 21L60 20L70 23L80 20L90 19L100 20" }, nodes: { all: 183, painted: 41 }, drawn_by: "NVIDIA GeForce RTX 4080" },
    },
  },
});
