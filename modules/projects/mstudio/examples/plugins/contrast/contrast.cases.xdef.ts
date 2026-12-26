import { defineCases } from "mstudio/define";

export default defineCases({
  cases: [
    {
      name: "black-on-white",
      steps: [{ ask: { op: "contrast.check", ink: "#000000", paper: "#ffffff" }, gives: { ratio: 21, text: true, strict: true } }],
    },
    {
      name: "an-orange-made-readable",
      steps: [
        { ask: { op: "contrast.check", ink: "#ff7a3d", paper: "#ffffff" }, gives: { text: false } },
        { ask: { op: "contrast.fix", ink: "#ff7a3d", paper: "#ffffff" }, gives: { changed: true } },
        { ask: { op: "contrast.check", ink: { $last: "/ink" }, paper: "#ffffff" }, gives: { text: true } },
      ],
    },
    { name: "enough-already", steps: [{ ask: { op: "contrast.fix", ink: "#1d4ed8", paper: "#ffffff" }, gives: { ink: "#1d4ed8", changed: false } }] },
    { name: "no-colour", steps: [{ ask: { op: "contrast.check", ink: "red", paper: "#ffffff" }, fails: "failed" }] },
  ],
});
