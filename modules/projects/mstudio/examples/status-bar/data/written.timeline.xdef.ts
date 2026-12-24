// The bar written anew by its three: the parts once, as functions, then a third of the bar each, at the same moment
// (data/making/written.requests.jsonl).
import { defineTimeline } from "hanim/define";
import { cut, type Look } from "./drawn.timeline.xdef";

const whole: Look = [640, 360, 1];

export default defineTimeline(cut("written", "data/making/written.requests.jsonl", [
  [65.4, 71.4, 1.2, "ada: write the parts once, as functions", whole],
  [73.2, 76.2, 0.75, "three at one file, at the same moment", whole],
]) as Parameters<typeof defineTimeline>[0]);
