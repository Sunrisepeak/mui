# hanim.studio examples

Twenty-nine animations to take away: each a document (`<name>.animation.xdef.json`) composed from hanim's recipe library, checked and drawn by the tests (`studio_test`: each reads, opens, has an end and moves through it). Copy one, change its shapes and timings, check it with `hanim document.check --file …`, look at it with `hanim document.render --file … --out … --frames 8`. Each strip is that command's output. A film cut from such documents: [One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot).

### attention-button

A call to action asks to be pressed: the button stretches like rubber, its arrow nudges twice (`rubber_band`, `nudge`).

![attention-button](media/attention-button.strip.png)

### bounce

A ball drops, bounces lower each time, rolls to a box and becomes it; a star springs open (`drop`, `move_to`, spring `scale_to`, `morph`, `wobble`).

![bounce](media/bounce.strip.png)

### card-shuffle

Three cards are dealt, reordered one after another, then two exchange places passing either side (`rise_in`, `reorder`, `swap`).

![card-shuffle](media/card-shuffle.strip.png)

### confetti

Confetti drops in piece after piece, spinning, and settles (`drop_in`, `spin`, `stagger`).

![confetti](media/confetti.strip.png)

### error-shake

A field refuses its input: it shakes and tints, a hint slides in, the caret blinks (`shake`, `fill_to`, `slide_in`, `blink`).

![error-shake](media/error-shake.strip.png)

### flash-alert

A warning zooms in and flashes three times (`zoom_in`, `flash`).

![flash-alert](media/flash-alert.strip.png)

### formula-morph

Two formulas appear, then change by structure: x² becomes x³ with only its exponent moving, a/b becomes a/(b+c) with its bar stretching and the new terms fading in where they stand (`formula` shapes, `fade_in`, `morph`).

![formula-morph](media/formula-morph.strip.png)

### graph-wave

A number plane with two functions of x drawn on it, y = 3 sin x · e^(−0.08x²) and y = x/2, fades in and nudges (`graph` shape, `fade_in`, `nudge`).

![graph-wave](media/graph-wave.strip.png)

### idle-cloud

An idle scene: a cloud bobs, the sun turns (`bob`, `spin`).

![idle-cloud](media/idle-cloud.strip.png)

### like-heart

A like: the heart pops in and beats, sparks pop around it and rise away (`pop_in`, `heartbeat`, `rise_out`).

![like-heart](media/like-heart.strip.png)

### live-shapes

The four ways two outlines make one, side by side and live: a disc crosses a card, turns into a star, comes back, grows and shrinks to nothing, while each card turns (`combine` with `keep`, `morph`, `rotate_to`, `scale_to`).

![live-shapes](media/live-shapes.strip.png)

### picture-in-picture

Two animations inside one, side by side: a lit ball in a film with a look of its own, and a cube turning in a world of its own, each in a rounded box that slides in, looping (`picture` with `animation`, `radius`, `start`, `loop`).

![picture-in-picture](media/picture-in-picture.strip.png)

### sine-draws-itself

A dot goes round a circle; a pen takes its height while it goes across; the way the pen has gone is the sine. Nothing is computed by hand: `at` [280, {"y": "dot"}], two `line`s, a `trace` with a gradient, `orbit` and `move_by`.

![sine-draws-itself](media/sine-draws-itself.strip.png)

### spark-and-label

A spark flies through a 3D scene while the camera goes round: a ring and its name stand where it is seen, as near as it is; a line runs to it from the foot of the picture; grains follow it, and the way it has gone in the world glows behind it, seen anew as the camera moves (`at` {"node"}, `line`, `trace` of a node with `glow`, an emitter `on` the ring).

![spark-and-label](media/spark-and-label.strip.png)

### loader-dots

A loader: three dots bob one after another (`bob`, `stagger`).

![loader-dots](media/loader-dots.strip.png)

### logo-reveal

A logo: the mark spins in, the words slide in after it, the mark breathes (`spin_in`, `slide_in`, `breathe`).

![logo-reveal](media/logo-reveal.strip.png)

### menu-open

A menu unfolds, its items slide in one after another, then it folds away (`unfold_in`, `slide_in`, `fold_out`, `fade_out`).

![menu-open](media/menu-open.strip.png)

### notification-badge

A notification: the bell swings, its clapper nudges, the badge pops in and does a tada (`swing`, `nudge`, `pop_in`, `tada`).

![notification-badge](media/notification-badge.strip.png)

### orbit-atom

An atom: the nucleus breathes, two electrons orbit at their own pace (`breathe`, `orbit`).

![orbit-atom](media/orbit-atom.strip.png)

### page-transition

A page transition: the old page slides away as the new one slides in, its title rises (`slide_out`, `slide_in`, `rise_in`).

![page-transition](media/page-transition.strip.png)

### play-pause

A play button pops in and morphs into pause (`pop_in`, `morph`, `pulse`).

![play-pause](media/play-pause.strip.png)

### progress-steps

Steps completed one by one, the last one celebrated (`fill_to`, `pulse`, `tada`, `stagger`).

![progress-steps](media/progress-steps.strip.png)

### sign-off

A signature: the name rises, its underline is written, a seal drops on, the underline is undrawn (`rise_in`, `write_in`, `drop_in`, `unwrite`).

![sign-off](media/sign-off.strip.png)

### success-check

Success: the disc pops in, the check is written along its outline, the disc pulses (`pop_in`, `write_in`, `pulse`).

![success-check](media/success-check.strip.png)

### toast

A toast rises in, its icon pulses, it waits, and sinks away (`rise_in`, `pulse`, `wait`, `sink_out`).

![toast](media/toast.strip.png)

### character-reach

A figure walks in and stops, its head following a ball and its hand pointing at it as the ball moves (a node's `character`: `plays`, `turns`, `looks`, `reaches`; `place_to`). The figure is `mannequin.glb`, which hanim.skeleton.cts makes from code (`cts::mannequin`, its test holds the file to it).

![character-reach](media/character-reach.strip.png)

### following-camera

A figure walks, then runs, and the camera goes with it: one smooth way through keys from wide to close and out again, following the figure a little late (`lag`), held by a hand (`camera_through`, `camera_hand`, a point that follows a node; `goes`).

![following-camera](media/following-camera.strip.png)

### throw-and-catch

A figure holds a light in its right hand, throws it up, catches it with the other and sets it on a stand: a node held at a joint (`at` a point), taken through a place to the other hand (`place_through`) and let go onto the stand (`place_to`), its head following all the way.

![throw-and-catch](media/throw-and-catch.strip.png)

### world-orbit

A 3D stage behind the plane: a crate turns through four keys by squad (`turn_through`), a ball rises, whitens and shrinks (`place_to`, `color3_to`, `scale3_to`) beside a surface y = 0.15 sin 3x cos 3z and the axes, while the camera orbits (`camera_orbit`); the plane's caption stays over it (`world` with box, sphere, surface and axes nodes).

![world-orbit](media/world-orbit.strip.png)

### typing-indicator

Someone is typing: the bubble pops in, its dots blink in turn (`pop_in`, `blink`).

![typing-indicator](media/typing-indicator.strip.png)

## A timeline

`reel.timeline.xdef.json` places three of the examples one after another on a video track (`bounce`, `card-shuffle`, `confetti`; ten seconds at 30 frames a second). `hanim timeline.check --file examples/reel.timeline.xdef.json` reads it, `timeline.at` says what plays at a moment, and `timeline.edit` splits, trims and moves its clips. Meng Studio's timeline designer shows and edits it.
