// Rive's side of src/machine.cpp: Rive's light switch (its runtime's own example, tests/unit_tests/assets/
// light_switch.riv: a boolean `On`, the animation states `Off` and `On`, 200 ms linear transitions between them,
// entered by `On`), written here with the light's x keyed (100 off, 300 on) where the example keys its opacity —
// the one change, since the runtime's JavaScript reads a node's x and not its opacity. 1000 instances of the
// artboard, each with its state machine; every switch turned over every 30th frame after the first (switch i at the
// frames where frame + i is a multiple of 30), each state machine advanced and applied a 60 Hz frame and the light's x read.
// Rive's lite WebAssembly runtime (@rive-app/canvas-advanced-lite) in node, nothing drawn; 300 frames to warm the
// JIT, 3000 measured. Its digest folds the places' bits, so a second run says whether it gives them again.
//
//   node rive-switch.mjs [--frames 3000] [--course N] [--unread] [--json]
import { readFileSync, statSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";

// The runtime makes an FPS counter and a scratch canvas when it starts: elements that nothing here draws on.
globalThis.document = { createElement: () => ({ style: {}, getContext: () => null }), body: { appendChild() {}, remove() {} } };

const args = process.argv.slice(2);
const frames = args.includes("--frames") ? Number(args[args.indexOf("--frames") + 1]) : 3000;
const course = args.includes("--course") ? Number(args[args.indexOf("--course") + 1]) : 0;
const asJson = args.includes("--json");
const unread = args.includes("--unread");  // the places not read: what the state machines' advance alone costs

// ── The file: Rive's binary format (major 7), its objects and properties by the keys of the runtime's generated
// headers (include/rive/generated/*_base.hpp; each property's type from core_registry.hpp). ──
const bytes = [];
const varuint = (value) => {
  do {
    let byte = value & 0x7f;
    value = Math.floor(value / 128);
    if (value) byte |= 0x80;
    bytes.push(byte);
  } while (value);
};
const float32 = (value) => { const view = new DataView(new ArrayBuffer(4)); view.setFloat32(0, value, true); bytes.push(...new Uint8Array(view.buffer)); };
const string = (text) => { const encoded = new TextEncoder().encode(text); varuint(encoded.length); bytes.push(...encoded); };
const color = (value) => { const view = new DataView(new ArrayBuffer(4)); view.setUint32(0, value, true); bytes.push(...new Uint8Array(view.buffer)); };
// An object: its type, then each property as key and value, then 0.
const object = (type, properties = []) => {
  varuint(type);
  for (const [key, kind, value] of properties) {
    varuint(key);
    if (kind === "uint") varuint(value);
    else if (kind === "double") float32(value);
    else if (kind === "string") string(value);
    else if (kind === "color") color(value);
    else if (kind === "bool") bytes.push(value ? 1 : 0);
  }
  varuint(0);
};
const key = { name: 4, parentId: 5, width: 7, height: 8, x: 13, y: 14, pathWidth: 20, pathHeight: 21, colorValue: 37, objectId: 51, propertyKey: 53,
  animationName: 55, frame: 67, interpolationType: 68, keyValue: 70, componentName: 138, boolValue: 141, animationId: 149, stateToId: 151,
  inputId: 155, opValue: 156, duration: 158 };
const type = { artboard: 1, shape: 3, ellipse: 4, solidColor: 18, fill: 20, backboard: 23, keyedObject: 25, keyedProperty: 26, keyFrameDouble: 30,
  linearAnimation: 31, stateMachine: 53, stateMachineLayer: 57, stateMachineBool: 59, animationState: 61, anyState: 62, entryState: 63,
  exitState: 64, stateTransition: 65, boolCondition: 71 };
bytes.push(..."RIVE".split("").map((c) => c.charCodeAt(0)));
varuint(7); varuint(0); varuint(0);  // major, minor, file id
varuint(0);                          // no properties the runtime would not know
object(type.backboard);
object(type.artboard, [[key.name, "string", "Switch"], [key.width, "double", 500], [key.height, "double", 500]]);
// The artboard's objects, counted from it (0): the light (1), its ellipse, its fill and the fill's colour.
object(type.shape, [[key.name, "string", "light"], [key.parentId, "uint", 0], [key.x, "double", 300], [key.y, "double", 130]]);
object(type.ellipse, [[key.parentId, "uint", 1], [key.pathWidth, "double", 178], [key.pathHeight, "double", 178]]);
object(type.fill, [[key.parentId, "uint", 1]]);
object(type.solidColor, [[key.parentId, "uint", 3], [key.colorValue, "color", 0xffffac00]]);
for (const [name, place] of [["Off", 100], ["On", 300]]) {
  object(type.linearAnimation, [[key.animationName, "string", name]]);
  object(type.keyedObject, [[key.objectId, "uint", 1]]);
  object(type.keyedProperty, [[key.propertyKey, "uint", key.x]]);
  object(type.keyFrameDouble, [[key.interpolationType, "uint", 1], [key.keyValue, "double", place]]);
}
object(type.stateMachine, [[key.animationName, "string", "Switch"]]);
object(type.stateMachineBool, [[key.componentName, "string", "On"], [key.boolValue, "bool", true]]);
object(type.stateMachineLayer, [[key.componentName, "string", "Layer 1"]]);
// Its states in order: Off (0), On (1), any (2), entry (3), exit (4); a transition and its condition after its state.
object(type.animationState, [[key.animationId, "uint", 0]]);
object(type.stateTransition, [[key.stateToId, "uint", 1], [key.duration, "uint", 200]]);
object(type.boolCondition, [[key.inputId, "uint", 0]]);                          // On is true
object(type.animationState, [[key.animationId, "uint", 1]]);
object(type.stateTransition, [[key.stateToId, "uint", 0], [key.duration, "uint", 200]]);
object(type.boolCondition, [[key.inputId, "uint", 0], [key.opValue, "uint", 1]]);  // On is not true
object(type.anyState);
object(type.entryState);
object(type.stateTransition, [[key.stateToId, "uint", 1]]);
object(type.boolCondition, [[key.inputId, "uint", 0]]);
object(type.stateTransition, [[key.stateToId, "uint", 0]]);
object(type.boolCondition, [[key.inputId, "uint", 0], [key.opValue, "uint", 1]]);
object(type.exitState);

// ── The runtime ──
const require = createRequire(import.meta.url);
const directory = dirname(require.resolve("@rive-app/canvas-advanced-lite/package.json"));
const version = JSON.parse(readFileSync(join(directory, "package.json"), "utf8")).version;
const RiveCanvas = (await import(join(directory, "canvas_advanced.mjs"))).default;
const wasm = join(directory, "rive.wasm");
const rive = await RiveCanvas({ wasmBinary: readFileSync(wasm), print: () => {}, printErr: () => {} });
const file = await rive.load(new Uint8Array(bytes));
if (!file) throw new Error("the runtime did not read the switch");

const play = (count, warm, measured, kept) => {
  const switches = [];
  for (let index = 0; index < count; ++index) {
    const artboard = file.artboardByName("Switch");
    const machine = new rive.StateMachineInstance(artboard.stateMachineByIndex(0), artboard);
    switches.push({ artboard, machine, on: machine.input(0).asBool(), light: artboard.node("light") });
  }
  const times = [], shown = [];
  let digest = 0xcbf29ce484222325n, sum = 0;
  const bits = new DataView(new ArrayBuffer(8));
  for (let frame = 0; frame < warm + measured; ++frame) {
    const begin = process.hrtime.bigint();
    for (let index = 0; index < count; ++index) {
      const one = switches[index];
      if (frame > 0 && (frame + index) % 30 === 0) one.on.value = !one.on.value;
      one.machine.advanceAndApply(1 / 60);
      if (unread) continue;
      const place = one.light.x;
      sum += place;
      bits.setFloat64(0, place, true);
      for (let byte = 0; byte < 8; ++byte) digest = ((digest ^ BigInt(bits.getUint8(byte))) * 0x100000001b3n) & 0xffffffffffffffffn;
    }
    if (frame >= warm) times.push(Number(process.hrtime.bigint() - begin) / 1e6);
    if (frame < kept) shown.push(switches[0].light.x);
  }
  for (const one of switches) { one.machine.delete(); one.artboard.delete(); }
  return { times, digest, sum, shown };
};

const first = play(1000, 300, frames, course);
const again = play(1000, 0, 300 + frames, 0);
const times = first.times.sort((a, b) => a - b);
const at = (p) => times[Math.min(times.length - 1, Math.ceil((p / 100) * times.length) - 1)];
const mean = times.reduce((a, b) => a + b, 0) / times.length;
const report = { benchmark: "machine/switch-1000", engine: `rive ${version} (canvas-advanced-lite)`, runtime: `node ${process.version}`, frames,
  mean_ms: mean, p50_ms: at(50), p95_ms: at(95), max_ms: times[times.length - 1], checksum: first.sum, digest: first.digest.toString(16).padStart(16, "0"),
  repeated: first.digest === again.digest, sought: false, runtime_bytes: statSync(wasm).size, course: first.shown };
console.log(asJson ? JSON.stringify(report) : `${report.benchmark}  ${report.engine} on ${report.runtime}: mean ${mean.toFixed(4)} ms, p50 ${at(50).toFixed(4)}, p95 ${at(95).toFixed(4)}, max ${report.max_ms.toFixed(4)}; digest ${report.digest}, repeated ${report.repeated}`);
