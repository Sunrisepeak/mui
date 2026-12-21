// MathJax's side of the formula corpus (omui-bench-formula --corpus): each formula of CORPUS through MathJax's TeX
// input (every package but bussproofs) and SVG output (fontCache "none") in display mode, one JSON line each: the SVG,
// and its box in ems (the SVG's width, height and vertical-align, in ex, times MathJax's x-height, 0.442 em).
//
//   node mathjax.mjs CORPUS OUT.jsonl
import { readFileSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
const require = createRequire(import.meta.url);
const { mathjax } = require("mathjax-full/js/mathjax.js");
const { TeX } = require("mathjax-full/js/input/tex.js");
const { SVG } = require("mathjax-full/js/output/svg.js");
const { liteAdaptor } = require("mathjax-full/js/adaptors/liteAdaptor.js");
const { RegisterHTMLHandler } = require("mathjax-full/js/handlers/html.js");
const { AllPackages } = require("mathjax-full/js/input/tex/AllPackages.js");

const adaptor = liteAdaptor();
RegisterHTMLHandler(adaptor);
const doc = mathjax.document("", {
  InputJax: new TeX({ packages: AllPackages.filter((name) => name !== "bussproofs") }),
  OutputJax: new SVG({ fontCache: "none" }),
});
const exHeight = 0.442;
const lines = readFileSync(process.argv[2], "utf8").split("\n").filter((line) => line.length);
const out = [];
let errors = 0;
for (const line of lines) {
  const svg = adaptor.firstChild(doc.convert(line, { display: true }));
  const text = adaptor.outerHTML(svg);
  if (text.includes("merror")) ++errors;
  const width = parseFloat(adaptor.getAttribute(svg, "width"));
  const total = parseFloat(adaptor.getAttribute(svg, "height"));
  const shift = (adaptor.getAttribute(svg, "style") || "").match(/vertical-align:\s*(-?[\d.]+)ex/);
  const depth = shift ? -parseFloat(shift[1]) : 0;
  out.push(JSON.stringify({ svg: text, width: width * exHeight, height: (total - depth) * exHeight, depth: depth * exHeight }));
}
writeFileSync(process.argv[3], out.join("\n") + "\n");
console.log(JSON.stringify({ formulas: lines.length, errors }));
