// The picture of Meng Studio's README: the film One Dot on the canvas, a person looking at one shot's properties and
// three agents at work on others. Drawn by
//
//   mstudio work still boards/window.requests.xdef.ts --at 3 --size 1440x900 --scale 1.5   (kept as ../../media/window.webp)
import { defineRequests } from "mstudio/define";

const shot = (name: string) => `src/shots/${name}.ts#${name}`;

export default defineRequests([
  {
    at: 0,
    as: "person:ana",
    request: { op: "workbench.layout.set", layout: { $format: "workbench@1", workbench: { home: "canvas", windows: [{ id: "main", title: "One Dot", root: { area: "canvas", editor: "canvas" } }] } } },
  },
  { at: 0.6, as: "person:ana", request: { op: "select", subject: "document", at: [`${shot("home")}/world/ball-2`] } },
  { at: 1.0, as: "agent:kit", request: { op: "ui.intend", text: "The sound where it wakes", subject: "document", at: shot("wake") } },
  { at: 1.2, as: "agent:kit", request: { op: "select", subject: "document", at: [shot("wake")] } },
  { at: 1.6, as: "agent:bo", request: { op: "select", subject: "document", at: [`${shot("reveal")}/world/figure`] } },
  { at: 2.0, as: "agent:ada", request: { op: "document.set", node: `${shot("walk")}/objects/curve`, property: "stroke", value: { color: "#3fa9ff", width: 9 } } },
]);
