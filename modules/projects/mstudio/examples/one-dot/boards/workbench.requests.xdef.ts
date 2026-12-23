// The making of One Dot in Meng Studio's workbench, as a third who sits with the two at work sees it: `walk` on the
// reference with its source beside it. A person selects the curve the light leaves — its line of the code is shown — and
// says what she wants of it; ada, an agent, goes there and changes its stroke, the picture follows, and she takes it
// back. Then `home`, the light seen near: ada changes one stretch of the stage's code, the colour of the ball of grains,
// the picture follows, and she takes that back too. Every line is a request the running workbench takes:
//
//   mstudio workbench film boards/workbench.requests.xdef.ts --scale 1.5 --out boards/workbench.webp
import { defineRequests } from "mstudio/define";

const shot = "src/shots/walk.ts#walk";
const curve = `${shot}/objects/curve`;
const home = "src/shots/home.ts#home";

export default defineRequests([
  { at: 0, as: "person:ana", request: { op: "workbench.area.switch", area: "preview", editor: "preview", of: shot } },
  { at: 0, as: "person:ana", request: { op: "workbench.area.state", area: "preview", state: { time: 4 } } },
  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "source", of: "src/shots/walk.ts", beside: "preview", side: "right", id: "source" } },
  { at: 0, as: "person:ana", request: { op: "workbench.area.open", editor: "annotations", of: shot, beside: "source", side: "bottom", id: "annotations" } },
  { at: 1, as: "person:ana", request: { op: "point", subject: "document", at: curve } },
  { at: 1.4, as: "person:ana", request: { op: "select", subject: "document", at: [curve] } },
  { at: 1.8, as: "person:ana", request: { op: "annotate", subject: "document", at: curve, text: "colder?" } },
  { at: 3, as: "agent:ada", request: { op: "point", subject: "document", at: curve } },
  { at: 3.6, as: "agent:ada", request: { op: "select", subject: "document", at: [curve] } },
  { at: 4.4, as: "agent:ada", request: { op: "document.set", node: curve, property: "stroke", value: { color: "#3fa9ff", width: 9 } } },
  { at: 6.4, as: "agent:ada", request: { op: "undo" } },

  { at: 8, as: "person:ana", request: { op: "workbench.area.switch", area: "preview", editor: "preview", of: home } },
  { at: 8, as: "person:ana", request: { op: "workbench.area.state", area: "preview", state: { time: 1 } } },
  { at: 8, as: "person:ana", request: { op: "workbench.area.switch", area: "source", editor: "source", of: "src/stage.ts" } },
  { at: 9, as: "agent:ada", request: { op: "select", subject: "document", at: [`${home}/world/ball-2`] } },
  {
    at: 10,
    as: "agent:ada",
    request: { op: "project.edit", texts: { "document/src/stage.ts": { find: 'inner < 3 ? "#ff7a08"', put: 'inner < 3 ? "#1f7bff"' } } },
  },
  { at: 12.5, as: "agent:ada", request: { op: "undo" } },
]);
