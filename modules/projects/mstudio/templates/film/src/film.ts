// The film whole: its shots one after another, and what is heard beside them. `mstudio render film`.
import { film } from "meng/video";
import { bank } from "./sounds";
import { greet } from "./shots/greet";
import { leave } from "./shots/leave";

export default film({
  size: [1280, 720],
  fps: 30,
  cut: [greet, { animation: leave, dissolve: 0.4 }],
  audio: { sounds: bank, cues: [{ sound: "rise", at: 0.2 }, { sound: "land", at: 1.2 }] },
});
