// Skia's PathOps on the outlines mlibs.geom combines (its tests/region_polygons_test.cpp compares the areas): the cases
// are made here from fixed numbers, combined by Path2D.op (@napi-rs/canvas, Skia's PathOps), and written with
// their results as SVG path data to modules/base/geom/tests/data/pathops.json.
//
//   node pathops.mjs ../../../../modules/base/geom/tests/data/pathops.json
// And what it costs: `node pathops.mjs --time` cuts one outline of 200 cubics by another that moves, the 120 frames
// region_combine_test times ours over, the operation alone.
import { writeFileSync, readFileSync } from 'node:fs';
import { Path2D } from '@napi-rs/canvas';

const k = 0.5522847498;
const n = (value) => Number(value.toFixed(6));
function circle(cx, cy, r) {
    const h = r * k;
    return `M${n(cx + r)} ${n(cy)}C${n(cx + r)} ${n(cy + h)} ${n(cx + h)} ${n(cy + r)} ${n(cx)} ${n(cy + r)}` +
        `C${n(cx - h)} ${n(cy + r)} ${n(cx - r)} ${n(cy + h)} ${n(cx - r)} ${n(cy)}` +
        `C${n(cx - r)} ${n(cy - h)} ${n(cx - h)} ${n(cy - r)} ${n(cx)} ${n(cy - r)}` +
        `C${n(cx + h)} ${n(cy - r)} ${n(cx + r)} ${n(cy - h)} ${n(cx + r)} ${n(cy)}Z`;
}
function rounded(x, y, w, h, r) {
    const c = r * (1 - k);
    return `M${n(x + r)} ${n(y)}L${n(x + w - r)} ${n(y)}C${n(x + w - c)} ${n(y)} ${n(x + w)} ${n(y + c)} ${n(x + w)} ${n(y + r)}` +
        `L${n(x + w)} ${n(y + h - r)}C${n(x + w)} ${n(y + h - c)} ${n(x + w - c)} ${n(y + h)} ${n(x + w - r)} ${n(y + h)}` +
        `L${n(x + r)} ${n(y + h)}C${n(x + c)} ${n(y + h)} ${n(x)} ${n(y + h - c)} ${n(x)} ${n(y + h - r)}` +
        `L${n(x)} ${n(y + r)}C${n(x)} ${n(y + c)} ${n(x + c)} ${n(y)} ${n(x + r)} ${n(y)}Z`;
}
function star(cx, cy, r, points, step) {
    let d = '';
    for (let i = 0; i < points; ++i) {
        const angle = (i * step * 2 * Math.PI) / points - Math.PI / 2;
        d += `${i === 0 ? 'M' : 'L'}${n(cx + r * Math.cos(angle))} ${n(cy + r * Math.sin(angle))}`;
    }
    return d + 'Z';
}
function blob(cx, cy, r, seed) {  // a closed cubic curve with wobbling handles, from a seed
    let state = seed >>> 0;
    const next = () => ((state = (Math.imul(state, 1664525) + 1013904223) >>> 0) / 4294967296);
    const count = 6, points = [];
    for (let i = 0; i < count; ++i) {
        const angle = (i * 2 * Math.PI) / count, radius = r * (0.7 + 0.6 * next());
        points.push([cx + radius * Math.cos(angle), cy + radius * Math.sin(angle), angle]);
    }
    let d = `M${n(points[0][0])} ${n(points[0][1])}`;
    for (let i = 0; i < count; ++i) {
        const [x0, y0, a0] = points[i], [x1, y1, a1] = points[(i + 1) % count];
        const t = r * 0.4;
        d += `C${n(x0 - t * Math.sin(a0))} ${n(y0 + t * Math.cos(a0))} ${n(x1 + t * Math.sin(a1))} ${n(y1 - t * Math.cos(a1))} ${n(x1)} ${n(y1)}`;
    }
    return d + 'Z';
}

const shapes = [
    ['circles', circle(0, 0, 10), circle(7, 3, 8)],
    ['circle and rounded rectangle', circle(5, 5, 9), rounded(0, 0, 18, 12, 4)],
    ['star and circle', star(0, 0, 12, 5, 2), circle(4, 0, 7)],
    ['blobs', blob(0, 0, 10, 7), blob(6, 2, 9, 11)],
    ['nested circles', circle(0, 0, 10), circle(1, 1, 4)],
    ['circles touching', circle(0, 0, 5), circle(10, 0, 5)],
    ['the same circle twice', circle(2, 3, 6), circle(2, 3, 6)],
    ['squares sharing an edge', 'M0 0L4 0L4 4L0 4Z', 'M4 1L8 1L8 3L4 3Z'],
];
const ops = [['unite', 2], ['subtract', 0], ['intersect', 1], ['exclude', 3]];
const rules = ['nonzero', 'evenodd'];
const cases = [];
for (const [name, first, second] of shapes)
    for (const [op, code] of ops)
        for (const rule of rules) {
            const a = new Path2D(first), b = new Path2D(second);
            a.setFillType(rule === 'evenodd' ? 1 : 0);  // Skia's FillType: 0 winding, 1 even-odd
            b.setFillType(rule === 'evenodd' ? 1 : 0);
            const result = a.op(b, code);
            cases.push({ name, op, rule, first, second, result: result.toSVGString(), result_rule: result.getFillTypeString() });
        }
if (process.argv[2] === '--time') {
    const blob = (x, y, radius, phase) => {
        const count = 200;
        const at = (which) => {
            const angle = (2 * Math.PI * which) / count, far = radius * (1 + 0.12 * Math.sin(9 * angle + phase));
            return [x + Math.cos(angle) * far, y + Math.sin(angle) * far];
        };
        const along = (which) => [(at(which + 1)[0] - at(which - 1)[0]) / 6, (at(which + 1)[1] - at(which - 1)[1]) / 6];
        const path = new Path2D();
        path.moveTo(...at(0));
        for (let which = 0; which < count; ++which) {
            const [from, to, leave, arrive] = [at(which), at(which + 1), along(which), along(which + 1)];
            path.bezierCurveTo(from[0] + leave[0], from[1] + leave[1], to[0] - arrive[0], to[1] - arrive[1], ...to);
        }
        path.closePath();
        path.setFillType(0);
        return path;
    };
    const took = [];
    for (let round = 0; round < 3; ++round)  // the first two warm the code up
        for (let frame = 0; frame < 120; ++frame) {
            const one = blob(0, 0, 100, 0), other = blob(frame * 1.25 - 20, 13, 80, frame * 0.05);
            const begun = performance.now();
            one.op(other, 0);
            if (round === 2) took.push(performance.now() - begun);
        }
    took.sort((a, b) => a - b);
    console.log(`PathOps: ${took[60].toFixed(3)} ms in the middle, ${took.at(-1).toFixed(3)} ms at worst`);
    process.exit(0);
}
const version = JSON.parse(readFileSync(new URL('./node_modules/@napi-rs/canvas/package.json', import.meta.url))).version;
writeFileSync(process.argv[2], JSON.stringify({ skia: `@napi-rs/canvas ${version} (Skia's PathOps)`, cases }, null, 1) + '\n');
