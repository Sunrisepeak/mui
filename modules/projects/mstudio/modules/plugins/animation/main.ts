// The animation designer's code: it reads a timeline through the design service (the `timeline` subject's time facet:
// each clip a span; and each clip's properties: its keyed ones typed `keys`) and keeps two settings, the frames a drag
// steps by and the clip whose curves and properties it shows. It writes no timeline itself: its view sends each edit
// as the person's request — a clip's start and length the timeline's own `timeline.edit`, keys through the editors'
// `studio.keys` (each changed property by its own write, in one transaction).
import { operation, request, state } from "mstudio/plugin";

let snap = 1;
let clip = "";

state(() => ({ snap, clip }), (kept: { snap: number; clip?: string }) => {
  snap = kept.snap;
  clip = typeof kept.clip === "string" ? kept.clip : "";
});

type Span = { address: string; label: string; start: number; end: number };
type Property = { name: string; type: string; value: unknown; unit?: string; write?: unknown };
type Key = [number, number] | [number, number, string];
type Time = { spans: Span[]; duration: number; rate: number };

// The timeline's time, or why there is none.
function time_of(of: string): { time?: Time; note?: string } {
  if (of === "") return { note: "name a timeline: the area's `of`" };
  const answered = request({ op: "time", subject: "timeline", at: of });
  if (!answered.data) return { note: answered.error ? answered.error.text : "no timeline here" };
  return { time: answered.data as Time };
}

function properties_of(address: string): Property[] {
  const answered = request({ op: "props", subject: "timeline", at: address });
  return answered.data ? (answered.data.properties as Property[]) : [];
}

// A row's id: a word of the clip's address and the property's name (`promo/picture/fight` `keys.opacity` → `promo_picture_fight_opacity`).
const row_id = (address: string, name: string) => `${address}_${name.replace(/^keys\./, "")}`.replace(/[^A-Za-z0-9]/g, "_");

// Each keyed property of a clip as a row on the timeline's time: its keys at the clip's start plus their own time, and
// where it is (`at`, `property`, `offset`), which `studio.keys` writes it back to.
function keyed_rows(span: Span): object[] {
  const rows: object[] = [];
  for (const property of properties_of(span.address)) {
    if (property.type !== "keys" || !Array.isArray(property.value)) continue;
    const keys = (property.value as Key[]).map((key) => {
      const made: { at: number; value: number; ease?: string } = { at: Math.round((span.start + key[0]) * 1e6) / 1e6, value: key[1] };
      if (key.length === 3) made.ease = key[2];
      return made;
    });
    const id = row_id(span.address, property.name);
    rows.push({ key: id, id, name: `${span.label} · ${property.name.replace(/^keys\./, "")}`, at: span.address, property: property.name, offset: span.start, keys, locked: property.write === undefined || property.write === null });
  }
  return rows;
}

operation("animation.timeline.clips", (asked: { of?: string; time?: number }) => {
  const of = typeof asked.of === "string" ? asked.of : "";
  const time = typeof asked.time === "number" ? asked.time : 0;
  const read = time_of(of);
  if (!read.time) return { rows: [], note: read.note };
  const rate = read.time.rate > 0 ? read.time.rate : 30;
  const rows = read.time.spans.map((span, index) => ({
    key: `clip${index}`,
    address: span.address,
    label: span.label,
    at: span.start,
    length: span.end - span.start,
    playing: span.start <= time && time < span.end,
    chosen: span.address === clip,
    step: snap / rate,
  }));
  return { rows, duration: read.time.duration, rate };
});

// Every clip's keyed properties, a row each: what the dope sheet shows.
operation("animation.timeline.keyed", (asked: { of?: string }) => {
  const read = time_of(typeof asked.of === "string" ? asked.of : "");
  if (!read.time) return { rows: [], note: read.note };
  return { rows: read.time.spans.flatMap(keyed_rows) };
});

// The chosen clip's keyed properties: what the curve editor draws, value over time.
operation("animation.timeline.curves", (asked: { of?: string }) => {
  const read = time_of(typeof asked.of === "string" ? asked.of : "");
  const span = read.time ? read.time.spans.find((one) => one.address === clip) : undefined;
  return { rows: span ? keyed_rows(span) : [] };
});

// The chosen clip's other properties: name and value, and whether a number is written by its request.
operation("animation.timeline.properties", (asked: { of?: string }) => {
  if (clip === "" || typeof asked.of !== "string" || !clip.startsWith(`${asked.of}/`)) return { rows: [] };
  return {
    rows: properties_of(clip)
      .filter((property) => property.type !== "keys")
      .map((property) => ({
        key: property.name,
        name: property.name,
        value: property.value,
        text: typeof property.value === "string" ? property.value : JSON.stringify(property.value),
        number: typeof property.value === "number" && property.write !== undefined && property.write !== null,
        unit: property.unit ?? "",
      })),
  };
});

// What the views are fitted to: the timeline's end and frames, the chosen clip's start and end, its values' range.
operation("animation.timeline.view", (asked: { of?: string }) => {
  const read = time_of(typeof asked.of === "string" ? asked.of : "");
  if (!read.time) return { rows: [] };
  const span = read.time.spans.find((one) => one.address === clip);
  let low = 0;
  let high = 1;
  for (const row of span ? keyed_rows(span) : [])
    for (const key of (row as { keys: { value: number }[] }).keys) (low = Math.min(low, key.value)), (high = Math.max(high, key.value));
  const room = (high - low) * 0.1 || 0.1;
  return {
    rows: [
      {
        key: "view",
        end: Math.max(read.time.duration, 1) * 1.05,
        rate: read.time.rate > 0 ? read.time.rate : 30,
        from: span ? span.start : 0,
        to: span ? span.end : 1,
        low: low - room,
        high: high + room,
        clip: span ? span.label : "",
      },
    ],
  };
});

operation("animation.timeline.choose", (asked: { clip: string }) => {
  if (typeof asked.clip !== "string") throw new Error("`clip` is a clip's address (`promo/picture/fight`), or empty for none");
  const before = clip;
  clip = asked.clip;
  return { clip, undo: { op: "animation.timeline.choose", clip: before }, changed: [{ at: "clip", property: "address", value: clip }] };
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
