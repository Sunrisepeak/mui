# Films

What a document can hold, shown by films made of one: longer than the [examples to take away](../examples/README.md), and with everything the format has.

## One dot

![One dot: a word swells as its dot lands, becomes hanim, a formula, a curve, a sea of points, a torus, a walking figure; time turns back to the first letter](media/one-dot.webp)

28.95 seconds, 1280 × 720, no cut: a dot lands on the i of "Hi", and everything after is something that was already there turning into something else. The dot is the film's lamp (`glow`, `reach`): it lights the letters, the sea, the figure and the air (`"look": {"like": "night"}`). [`one-dot.animation.xdef.json`](one-dot.animation.xdef.json) is the whole of it: 20 KB of JSON without its spaces (and [`mannequin.glb`](mannequin.glb), the figure that walks).

| Seconds | What happens | What does it |
|---|---|---|
| 0 – 1.4 | "Hi" is written thin and swells to its heaviest as the dot lands | `text` at two weights, a `morph`; `emitters` at the marker `hit` |
| 1.4 – 4.8 | "Animation" comes a letter at a time; "ation" is knocked loose; H turns into h, A gives way to a: hanim, in one gradient | `split` letters, `arc_to`, a morph a letter (corner to corner), the gradient carried through it |
| 4.8 – 10.8 | e^{iπ} + 1 = 0 becomes e^{iθ} = cos θ + i sin θ: what goes leaves, the = moves, what comes is written; the dot goes round, and the grains it leaves are the sine | `formula`, `orbit`, an emitter `on` an object: no one drew the curve |
| 10.8 – 14.9 | The sine is the edge of a sea in space, seen from the side; the sea becomes a torus | a `cloud` of 70,000 points in five colours, `flow_to`, `camera_to`; the lens `focus` on the dot |
| 14.9 – 21.1 | The points settle on a figure that walks, looks at the dot and touches it; it bursts into sparks that gather into "any moment." | `character` (its clips, `looks`, `reaches`), `flow_to` onto its skin, `burst` from the dot, `flow_to` onto a text |
| 21.1 – 24.4 | Time runs back through all of it, to the first stroke | `rewind`: every frame is a function of its time |
| 24.5 – 29 | "hello animation", for short: hanim | letters that leave, each its own way |

```sh
hanim document.render --file one-dot.animation.xdef.json --out frames/f --to webp --fps 30
meng video render one-dot.animation.xdef.json --out one-dot.webm      # a film, on every core
```

A frame is drawn by the CPU, eight looks at the shutter's half-turn for each: `--fps 60`, 1,737 frames, took 4 min 28 s on every core of an i9-13900K that was building as well (2026-12-23). Every frame can be asked for alone, in any order, and is the same to the bit. Its sound — a score and the cues on their frames — is Meng Studio's ([one-dot](../../../../mstudio/examples/one-dot)).
