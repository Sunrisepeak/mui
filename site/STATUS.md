# STATUS — site

This repository's open tasks and reds, at most 200 lines; a row a task (at most 600 characters, with its evidence). Dated facts; what is done is in the commits. Started 2026-12-18 from the system's record of the same tasks.

## Tasks

| Task | State | Evidence and what is left |
|---|---|---|
| ST7 (G5) the page (by an agent in Live Design, TS) and the minimal documents | in progress (step 12 done) | The page built for the Web at `/`, the documents behind it; published. `bench sites`: a route 2.4 kB (Starlight 53.9), build 27 ms (mdBook 41); 1,000 pages 13.2 → 1.26 s, a page 88.9 → 10.7 kB. The page links its documents, a step of its design (the show 24.2 s, 26% still). Owed: red 148; the link in a browser |
| ST6 delivery: the manifest, the budgets, Pages | done (published) | `delivery.budget.xdef.json`: a cold visit on a 20 Mbit/s, 40 ms connection: bytes before the first frame (≤ 1.2 MB), in all (≤ 1.8 MB) and the first contentful paint (≤ 1000 ms); Pages publishes the page and the documents as served |
| AG3 the show in the page; the site's first screen | acceptance met (steps 1–7); a side by side owed | `design.show`; a replay played as its show; a beat paced by its measured motion. `show_test`: 13.7 s, 66% still → 21.5 s, 24% (held ≤ 30%); held while unseen. Owed: a named side by side |
| AG4 a show as a film; its sound | in progress | the show's score in the timeline: WebM 2,359,853 B with sound, 1,962,396 without; the site's score (10 bars, 100 a minute). Owed: red 181 (the browser's audio clock) |
| AG6 cold start on the site (D-192) | done here; A waits for RL1 | a fresh session, no skill, one program: the site by its command 12 of 12 (5 commands, 9.7k fresh tokens, 24 s at the median) and by its address 12 of 12 (3; 10.2k; 15 s) |
| SP6 its repository's shape | done (local) | README, twin, AGENTS, STATUS; the page's detail moved to `app/README.md`; `mui-system split site` writes them at the root |

## Reds

- **148** (the site's one page over the size budget): open (half). Before its first frame 1,190,677 B (≤ 1.2 MB; 1,374,144 at 1a030e10), first frame 793 ms; fonts −111 kB, no RTTI −25, LTO −24, HarfBuzz −20; `transfer.total` 2,465,715 B (≤ 1.8 MB: the deferred half, whole faces on demand); D-247's 1.1 MB is 89 kB off.
- **180** (Pages: the path fails "while it waits, the O breathes" on CI, five identical frames): open; here 27 of 27 pass. Lead: CI's software frames during the show let the frame governor lower motion, and a waiting page draws no frames to raise it.
- **181** (the show's sound in a browser is up to 40.0 ms from the show; bar a frame, 16.7 ms): open; the `<audio>` element's clock is coarse; lead: pace the element by a smoothed estimate of its clock.
