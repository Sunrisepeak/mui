import { defineOps } from "mlibs/define";

export default defineOps({
  product: "contrast",
  doc: "Whether an ink reads on a paper: the contrast of two colours as WCAG 2.2 measures it (1 to 21), what it is enough for, and the nearest ink of the same hue that is enough. It changes nothing.",
  operations: [
    {
      name: "contrast.check",
      effect: "read",
      summary: "The contrast of an ink on a paper, and whether it is enough for body text (4.5), large text and shapes (3) and AAA body text (7)",
      params: [
        { name: "ink", type: "string", doc: "a colour, #rrggbb" },
        { name: "paper", type: "string", doc: "the colour under it, #rrggbb" },
      ],
      result: "json",
      examples: [{ op: "contrast.check", ink: "#ff7a3d", paper: "#ffffff" }],
    },
    {
      name: "contrast.fix",
      effect: "read",
      summary: "The nearest ink of the same hue and colourfulness that is enough on the paper: darker or lighter, whichever moves less",
      params: [
        { name: "ink", type: "string" },
        { name: "paper", type: "string" },
        { name: "ratio", type: "number", doc: "the contrast wanted (none: 4.5)", optional: true },
      ],
      result: "json",
      examples: [{ op: "contrast.fix", ink: "#ff7a3d", paper: "#ffffff" }],
    },
  ],
  tasks: [
    {
      name: "make-it-readable",
      summary: "Find the nearest ink that reads on a paper",
      doc: "contrast.fix keeps the ink's hue and colourfulness and moves its lightness the least that is enough; the contrast it reaches is in its answer.",
      steps: [{ op: "contrast.fix", ink: "#ff7a3d", paper: "#ffffff" }],
    },
  ],
});
