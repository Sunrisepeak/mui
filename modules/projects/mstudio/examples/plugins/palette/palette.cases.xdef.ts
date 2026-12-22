import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "set-then-undo",
      steps: [
        { ask: { op: "palette.set", name: "accent", value: "#1d4ed8" } },
        { ask: { op: "props", subject: "palette", at: "accent" }, gives: { properties: [{ name: "value", value: "#1d4ed8" }] } },
        { ask: { op: "undo" } },
        { ask: { op: "props", subject: "palette", at: "accent" }, gives: { properties: [{ value: "#ff7a3d" }] } },
      ],
    },
    {
      name: "each-on-each",
      steps: [
        {
          ask: { op: "palette.pairs" },
          gives: {
            pairs: [
              { ink: "ink", paper: "paper", text: true },
              { ink: "ink", paper: "accent", text: true },
              { ink: "paper", paper: "ink", text: true },
              { ink: "paper", paper: "accent", text: false },
              { ink: "accent", paper: "ink", text: true },
              { ink: "accent", paper: "paper", text: false },
            ],
          },
        },
      ],
    },
    { name: "no-name", steps: [{ ask: { op: "palette.set", name: "My Colour", value: "#000000" }, fails: "failed" }] },
  ],
  design: { address: "accent", property: "value", value: "#1d4ed8" },
});
