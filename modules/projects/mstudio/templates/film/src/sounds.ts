// What the film sounds like: layers of waves, each with its envelope.
import { sounds } from "meng/audio";

export const bank = sounds({
  rise: { layers: [{ wave: "sine", pitch: [330, 660], length: 0.6, gain: 0.25, envelope: { attack: 0.05, release: 0.4 } }] },
  land: { layers: [{ wave: "sine", pitch: [180, 60], length: 0.35, gain: 0.6, envelope: { attack: 0.002, release: 0.3 } }] },
});
