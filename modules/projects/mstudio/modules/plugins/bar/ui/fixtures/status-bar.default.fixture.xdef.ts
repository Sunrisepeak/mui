// The bar as it is looked at in Meng Studio's preview: a project open, one agent at work, nothing under way elsewhere.
import { defineFixture } from "omui/viewdoc";

export default defineFixture({
  width: 1280,
  height: 40,
  theme: ["neutral_bar", "compact"],
  signals: {
    room: { start: 38, end: 0 },
    project: { title: "One Dot", kept: "", tone: "", shared: "" },
    now: { who: "agent:ada", name: "ada", number: 1, words: "Light the ridge from the left", mine: false, seconds: 4 },
    busy: true,
    steps: { back: "Move the camera", again: "" },
    keys: { find: "Ctrl+K", save: "Ctrl+S", undo: "Ctrl+Z", redo: "Ctrl+Shift+Z" },
    status: {
      branch: "main",
      plugins: { active: 12, failed: 0 },
      jobs: [],
      window: { frames: { moving: true, rate: 120, low: 118, work_ms: 1.4, missed: 0, line: "M0 20L10 18L20 22L30 20L40 19L50 21L60 20L70 23L80 20L90 19L100 20" }, nodes: { all: 183, painted: 41 }, drawn_by: "NVIDIA GeForce RTX 4080" },
    },
  },
  // The same in a narrower window (what has no room leaves whole, the lowest priority first), and in Chinese.
  variants: { medium: { width: 960 }, narrow: { width: 640 }, chinese: { language: "zh-Hans" } },
});
