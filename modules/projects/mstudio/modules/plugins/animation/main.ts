// The timeline designer's code: it reads a timeline through the design service (the `timeline` subject's time facet:
// each clip a span) and keeps one setting, the frames a drag steps by. It writes no timeline itself: its view sends
// each edit as the person's request, the timeline's own `timeline.edit`.
import { operation, request, state } from "mstudio/plugin";

let snap = 1;

state(() => ({ snap }), (kept: { snap: number }) => {
  snap = kept.snap;
});

type Span = { address: string; label: string; start: number; end: number };

operation("animation.timeline.clips", (asked: { of?: string; time?: number }) => {
  const of = typeof asked.of === "string" ? asked.of : "";
  const time = typeof asked.time === "number" ? asked.time : 0;
  if (of === "") return { rows: [], note: "name a timeline: the area's `of`" };
  const answered = request({ op: "time", subject: "timeline", at: of });
  if (!answered.data) return { rows: [], note: answered.error ? answered.error.text : "no timeline here" };
  const rate = answered.data.rate > 0 ? answered.data.rate : 30;
  const rows = (answered.data.spans as Span[]).map((span, index) => ({
    key: `clip${index}`,
    address: span.address,
    label: span.label,
    at: span.start,
    length: span.end - span.start,
    playing: span.start <= time && time < span.end,
    step: snap / rate,
  }));
  return { rows, duration: answered.data.duration, rate };
});

operation("animation.timeline.snap", (asked: { frames: number }) => {
  if (!Number.isInteger(asked.frames) || asked.frames < 1 || asked.frames > 120) throw new Error("`frames` is a whole number from 1 to 120");
  const before = snap;
  snap = asked.frames;
  return {
    frames: snap,
    undo: { op: "animation.timeline.snap", frames: before },
    changed: [{ at: "snap", property: "frames", value: snap }],
  };
});
