# The framework

A match between two fighters, one frame (1/60 s) at a time, in fixed-point numbers, with rollback. The core depends on the standard library alone; drawing, sound, devices and a network read its state and events from outside.

```cpp
import gongfu;

const gongfu::Fighter fighter = *gongfu::compile(definition);   // a checked fighter; problems listed
gongfu::Match match(system, fighter, fighter);
match.tick(gongfu::pad(6), gongfu::pad(5, gongfu::bit(gongfu::Button::lp)));
const gongfu::State saved = match.state();                      // a rollback's save: one copy
match.restore(saved);                                           // and its load
```

## Inputs and commands

A `Pad` is what one player holds in a frame: four directions and six buttons. The log keeps the last 64 frames as the fighter saw them, directions in numpad notation relative to its facing, and is part of the state. SOCD is resolved before anything reads it. A command is a motion in a window (236, 214, 623, 63214), a dash (66, 44), a charge (back or down held, then the other way), a direction held at the press and any or all of the buttons, with a buffer. When moves of the same priority match, the more particular command wins.

## Data

A fighter's body and moves and the system's rules are data; `compile` checks a fighter and resolves its cancels, `check` checks a system. A move has its frames; hits (boxes, damage, chip, hitstun, blockstun, hitstop by side, pushback, level, knockdown, launch with juggle points, impact profile); cancels on contact; invulnerability by kind; hurtboxes on some frames; movement; throws; projectiles; meter cost and gain. The system holds combo scaling, counter hits, the round, the stage, proximity guard and SOCD.

## The match

- Both fighters decide from the frame's start, move, are pushed apart and kept on the stage. Strikes, throws and projectiles are all found before any is applied, so two on one frame trade.
- High blocks either way, low only crouching, overhead only standing. A throw breaks when both throw or when the defender presses LP+LK in its window; no one is thrown just after wake-up, hitstun or blockstun.
- Each fighter stands still for its own hitstop; in a super's flash everything stands still, the timer too.
- A launch gives juggle points and each hit in the air spends some; with too few the defender air-resets and lands free.
- Meter: three bars; a defender gains a tenth of the damage taken; a super's level is its bars, locks its scaling at the first hit (floors 30, 40, 50%) and gives no meter back.
- Posture: a blocked move costs posture; a full bar is a guard break of 40 frames. It recovers after 45 quiet frames, half as fast holding back and twice as fast going forward.
- Clashes: two strikes whose boxes meet; a super wins; within 2 frames the heavier wins (equal weight changes nothing); else the fresher strike. A deflect (back pressed afresh at most 3 frames before a hit) costs no posture or chip and never works on a super.
- A round ends at a K.O. or the clock (`over`, `winner`) and then plays on as its finish: no pad is read and nothing lands, so a K.O. can be shown.

The state is one block of plain data without padding, checked at compile time; `checksum` hashes its bytes, and `events()` is what happened in the last frame.

## Around the core

| Part | What |
|---|---|
| [present2d](../modules/present2d) (`gongfu.present2d`) | A match drawn in 2D ([detail](present2d.md)): a pure function of the state and its events |
| [training](../src/training) (`gongfu.training`) | What training mode shows, measured from the match: input history, frame meter, advantage, combo, a recorded dummy, move-list frame data |
| [ai](../src/ai) (`gongfu.ai`) | A computer opponent that sees the other side a reaction late, seeded so a round plays the same; rounds and records that the roster's balance is tuned by |
| [studio](../apps/gongfu-studio) (`gongfu.studio`) | Making fighters: bake hurtboxes from looks, check them, embed them, draw contact sheets and play every pair |
| [rules](../modules/rules) (`gongfu.rules`) | The build rule: a program's fighters become a module partition; a stale bake fails the build |
| [data](../modules/data) (`gongfu.data`) | Characters and rules as files, read with every problem at its line and column, moves in numpad notation |

## What is held

[gongfu_test](../tests/gongfu_test.cpp) holds the numbers, the input reading, the data's problems, movement, frame data measured as declared, blocking, cancels, counter hits, throws, projectiles, clashes and invulnerability, and 10,000 rollbacks of random depth over 10,000 random frames leaving every frame's state the bytes of a run without them; the hash is pinned, the same on GCC, LLVM and WebAssembly. The loop that rolls back:

<!-- code: tests/gongfu_test.cpp#rollback -->
```cpp
for (int i = 0; i < frames; ++i) {
    saved.push_back(rolled.state());
    rolled.tick(inputs[static_cast<std::size_t>(i)].first, inputs[static_cast<std::size_t>(i)].second);
    const int back = 1 + static_cast<int>(depth.next() % 10);
    if (back <= i + 1) {
        rolled.restore(saved[static_cast<std::size_t>(i + 1 - back)]);
        for (int j = i + 1 - back; j <= i; ++j) rolled.tick(inputs[static_cast<std::size_t>(j)].first, inputs[static_cast<std::size_t>(j)].second);
        ++rollbacks;
    }
    if (rolled.checksum() != hashes[static_cast<std::size_t>(i)]) ++mismatches;
}
expect(rollbacks >= 9990 && mismatches == 0) << std::format("{} rollbacks, {} frames differ", rollbacks, mismatches);
```

[rules_test](../tests/rules_test.cpp) checks the system's rules one by one (dashes, falling projectiles, back throws, anti-airs, juggles, posture, clashes, deflects, supers) and 5,000 rolled-back frames of them against a straight run.
