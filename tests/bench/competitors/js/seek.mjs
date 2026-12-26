// three.js's side of src/seek.cpp (EV4): a 64-joint animated hierarchy sought to
// 2000 times in an order of its own, each seek's every joint (position, rotation, scale) read — through
// AnimationMixer.setTime, which is how a page sets a moment of an animation (no clock, no frame loop). The data
// is the other side's (`--data FILE`, the file `omui-bench-seek --data` writes): the same keys, the same times.
//
//   node seek.mjs --data FILE [--rounds N] [--reference FILE]
//
// One JSON line: the series, the key, the median and p95 microseconds of a seek, whether a second order of the
// same times gave the same bits for each time (`same_bits`), the digest of the first order's results, and — when
// the other side's references are given — the largest difference from them.
import { readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import * as THREE from 'three';

const args = process.argv.slice(2);
const value = (name, fallback) => (args.includes(name) ? args[args.indexOf(name) + 1] : fallback);
const data = JSON.parse(readFileSync(value('--data'), 'utf8'));
const rounds = Number(value('--rounds', '1'));
const reference = value('--reference') ? JSON.parse(readFileSync(value('--reference'), 'utf8')) : null;

// The hierarchy: a node a joint, each under its parent.
const nodes = data.parents.map((_, index) => {
    const node = new THREE.Object3D();
    node.name = `n${index}`;
    return node;
});
const root = new THREE.Object3D();
data.parents.forEach((parent, index) => (parent < 0 ? root : nodes[parent]).add(nodes[index]));

const tracks = [];
for (const track of data.tracks) {
    const name = `n${track.joint}`;
    tracks.push(new THREE.VectorKeyframeTrack(`${name}.position`, track.times, track.translation, THREE.InterpolateLinear));
    tracks.push(new THREE.QuaternionKeyframeTrack(`${name}.quaternion`, track.times, track.rotation, THREE.InterpolateLinear));
    tracks.push(new THREE.VectorKeyframeTrack(`${name}.scale`, track.times, track.scale, THREE.InterpolateLinear));
}
const clip = new THREE.AnimationClip('seek', data.duration, tracks);
const mixer = new THREE.AnimationMixer(root);
const action = mixer.clipAction(clip);
action.play();

const seek = (time) => {
    mixer.setTime(time);
};

// What a seek leaves: every joint's position, quaternion and scale, as the node holds them (doubles, three's
// own; the values it was given were float32 and its interpolants write float32).
const read = (out) => {
    let at = 0;
    for (const node of nodes) {
        out[at++] = node.position.x, out[at++] = node.position.y, out[at++] = node.position.z;
        out[at++] = node.quaternion.x, out[at++] = node.quaternion.y, out[at++] = node.quaternion.z, out[at++] = node.quaternion.w;
        out[at++] = node.scale.x, out[at++] = node.scale.y, out[at++] = node.scale.z;
    }
    return out;
};

const floats = nodes.length * 10;
const buffer = new Float64Array(floats);
const digest = (values) => createHash('sha256').update(Buffer.from(values.buffer, values.byteOffset, values.byteLength)).digest('hex').slice(0, 16);

const times = data.seeks;
const shuffled = [...times.keys()].sort((a, b) => ((a * 2654435761) >>> 0) - ((b * 2654435761) >>> 0));  // an order of its own, fixed

// Each seek's digest in the given order, and the time of each.
const run = (order) => {
    const digests = new Array(times.length);
    const spent = new Array(times.length);
    for (const index of order) {
        const begun = process.hrtime.bigint();
        seek(times[index]);
        read(buffer);
        spent[index] = Number(process.hrtime.bigint() - begun) / 1000;
        digests[index] = digest(buffer);
    }
    return { digests, spent };
};

// Warm up, then the rounds, in the two orders alternately.
run([...times.keys()]);
const medians = [], p95s = [];
let same = true, first = null;
for (let round = 0; round < rounds; round += 1) {
    const forward = run([...times.keys()]);
    const other = run(shuffled);
    for (let index = 0; index < times.length; index += 1) if (forward.digests[index] !== other.digests[index]) same = false;
    if (!first) first = forward.digests;
    const all = [...forward.spent, ...other.spent].sort((a, b) => a - b);
    medians.push(all[all.length >> 1]);
    p95s.push(all[Math.floor(all.length * 0.95)]);
}
const middle = (values) => [...values].sort((a, b) => a - b)[values.length >> 1];

let largest = null;
if (reference) {
    largest = 0;
    for (const probe of reference.probes) {
        seek(probe.time);
        read(buffer);
        for (let at = 0; at < floats; at += 10) {
            // q and −q are one rotation.
            let along = 0;
            for (let index = at + 3; index < at + 7; index += 1) along += buffer[index] * probe.values[index];
            for (let index = at; index < at + 10; index += 1) {
                const side = along < 0 && index >= at + 3 && index < at + 7 ? -1 : 1;
                largest = Math.max(largest, Math.abs(buffer[index] * side - probe.values[index]));
            }
        }
    }
}

if (largest > 1e-3) {
    console.error(`seek.mjs: ${largest} from the other side's joints at the most: not the same animation, so its time says nothing`);
    process.exit(1);
}

console.log(JSON.stringify({
    series: 'three', scene: 'seek-64x121', version: THREE.REVISION, seeks: times.length, rounds,
    median_us: middle(medians), p95_us: middle(p95s), same_bits: same,
    digest: createHash('sha256').update(first.join('')).digest('hex').slice(0, 16), largest_difference_from_hanim: largest,
}));
