// The world panel's code: the seats and the consequences of a world of meng's (the subject `world`), read as an agent
// reads them, and play, stop and step sent as its requests. It keeps no state; the person sits through Meng Studio's
// `studio.sit`, in the view.
import { operation, request } from "mstudio/plugin";

type Asked = Record<string, unknown>;
type Seat = { at: string; view: string; tier: string; sitter: string | null };
type Mark = { time: number; kind: string; one: string; other: string };

const text = (value: unknown) => (typeof value === "string" ? value : "");

// A request whose refusal is the panel's, with what the subject said.
function asked(request_: Asked): Record<string, unknown> {
  const answered = request(request_);
  if (!answered.data) throw new Error(answered.error ? answered.error.text : `${String(request_.op)} answered nothing`);
  return answered.data as Record<string, unknown>;
}

operation("world.panel.seats", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  const state = request({ op: "world.state" });
  if (!state.data) return { rows: [], playing: false, note: "not played: Play builds the world from its document" };
  const seats = ((state.data as { seats?: Seat[] }).seats ?? []).filter((seat) => of === "" || seat.at.startsWith(`${of}/`));
  // A row's key is a word (its node's name): the address with what is not a letter, a digit, `-` or `_` made `_`.
  const rows = seats.map((seat) => ({
    key: seat.at.replace(/[^A-Za-z0-9_-]/g, "_"),
    at: seat.at,
    view: seat.view,
    tier: seat.tier,
    sitter: seat.sitter ?? "",
    shown: `${seat.at} · ${seat.view} · ${seat.sitter ?? "empty"}`,
  }));
  return { rows, playing: true, frame: (state.data as { frame?: number }).frame ?? 0 };
});

operation("world.panel.events", (asked_: { of?: string }) => {
  const of = text(asked_.of);
  if (of === "") return { rows: [] };
  const ran = asked({ op: "world.consequences", node: of });
  const marks = (ran.marks as Mark[]) ?? [];
  const rows = marks.slice(0, 24).map((mark, index) => ({
    key: String(index),
    kind: mark.kind,
    one: mark.one,
    other: mark.other,
    shown: `${mark.time.toFixed(2)} s · ${mark.one} ${mark.kind === "touch" ? "touches" : "parts from"} ${mark.other}`,
  }));
  return { rows, expectations: ran.expectations ?? [] };
});

operation("world.panel.play", (asked_: { of: string; pace?: string }) => {
  const played = asked({ op: "world.play", node: text(asked_.of), pace: text(asked_.pace) || "live" });
  return { ...played, undo: [{ op: "world.stop" }] };
});

operation("world.panel.stop", () => {
  const before = request({ op: "world.state" }).data ? asked({ op: "world.stop" }) : { stopped: null };
  const was = text((before as { stopped?: unknown }).stopped);
  return { ...before, undo: was === "" ? [] : [{ op: "world.play", node: was }] };
});

operation("world.panel.step", (asked_: { steps?: number }) => {
  const state = request({ op: "world.state" });
  if (!state.data) return { played: 0, note: "not played: Play builds the world from its document", undo: [] };
  const frame = (state.data as { frame?: number }).frame ?? 0;
  const stepped = asked({ op: "world.step", steps: asked_.steps ?? 30 });
  return { ...stepped, undo: [{ op: "world.seek", frame }] };
});
