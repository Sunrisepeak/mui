// The same work whole, eight minutes in eight seconds, the window seen from where it stands.
import { defineTimeline } from "mstudio/define";

export default defineTimeline({
  name: "making-whole",
  rate: 60,
  size: [1280, 720],
  tracks: [
    { name: "work", kind: "video", clips: [{ name: "all of it", source: "data/making/2026-12-24.requests.jsonl", at: "0s", length: "8s", in: "30s", speed: 59 }] },
    { name: "captions", kind: "events", clips: [{ name: "eight minutes of it, in eight seconds", source: "caption", at: "300ms", length: "7400ms", fade: { in: "300ms", out: "300ms" } }] },
    { name: "camera", kind: "animation", clips: [{ name: "all of it", at: "0s", length: "8s", properties: [{ name: "zoom", keys: [["0s", 1]] }] }] },
  ],
});
