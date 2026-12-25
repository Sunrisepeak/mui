# The page

The page holds the logo, one sentence, the Live Design key and the install, in four states of one picture. GitHub Pages publishes it at https://meng-engine.github.io/site/. It is TypeScript ([src/main.ts](../src/main.ts)) run by the player, made by an agent in Live Design. The brand: the logo is `mui` in a circle; the mascot is Mui's head in the same circle.

## States

| State | What it says |
|---|---|
| At rest | the logo, the sentence, the room around them; the install is the one accented action, Live Design a quiet key under the logo |
| Live Design | the page back to its sketch and grown again step by step; the logo's circle is the course of the steps, inked as far as the design has come; under the key, the step, its maker and the source written |
| Waiting | the prompt copied; the circle open, a fainter, wider circle breathing round it |
| Connected | the circle closed, Mui's head in it, the visitor's agent and its omui beside it; what the agent changed is outlined and named for that moment |

An agent drives the states with the same operations and pixels as a person's window:

```sh
omui-player --manifest site --serve --size 1280x800 --agent-name site
omui agent invoke site page.state '{"state":"waiting"}'
omui agent wait site --settled true
omui agent capture site --out waiting.png
```

`tests/page_test.cpp` does the same without a window: it sets each state, reads what each says in the tree (the logo, the sentence, the keys, the course at its step, the agent's chip), checks that each is a different picture and that returning to rest gives the first again, and writes the pictures of [src/README.md](../src/README.md).

## Drawn with

- `path` (omui.ui.base) draws the circle, the word and Mui's head, scaled from their view boxes; the waiting circle is the same path with `trim`.
- `timeline` (omui.ui.base) lays the design's eight steps along the circle; the circle's stroke is the course, the timeline adds the marks and the playhead.
- `segmented`, `button` and `text` come from the theme's defaults; the colours are ink `#1e1b4b` and accent `#4f46e5` on `#faf9f6`.
- The page carries a copy of the mascot's rows ([assets/brand](../assets/brand)); the script does not read the brand's file.

## Made in Live Design

`tests/design_test.cpp` designs the page through the designer's verbs, the ones an agent reaches over MCP (`design_*`), from what `omui new` writes ([start.ts](../data/design/start.ts)). Each step is a commit of the design's history: the template; the agent's drafts; Mui and the four states; the person's edit of the sentence; the agent reading the history back; a branch tried and left; the Live Design key playing the design.

The page ends as `src/main.ts` is. Its history ships as [main.replay.xdef.json](../data/design/main.replay.xdef.json): ten steps, each in its maker's words (`agent:designer` or `person:maintainer`), which [omui.config.ts](../omui.config.ts) names. The Live Design key plays it in place (`generate.replay`): each step is the real page as it was, its maker framed at what it built, played as a show with its sound only when the person turns it on. `OMUI_EXAMPLE_WRITE=1` writes the page and the replay instead of comparing them.

## A visitor's agent

Copy starts looking for the visitor's own agent through a bridge on their machine and puts the chosen words on the clipboard with a pairing code; the page shows the same code and waits. `omui connect <code>` pairs, and the page turns connected, naming the agent, its omui and its platform. If the bridge goes, it waits again.

Linked, the page is the agent's to design: it reads the source (`omui page design.sources`), rewrites it and runs it within a frame (`design.edit`). The edits stay in that visitor's browser; nothing goes to a server, and a reload shows the page as it ships. The designer ships with the page and starts only when the link pairs. One agent's plan is [visitor-agent.json](../tests/visitor-agent.json); the test and `site-devtools check site path` apply it.

While the design plays, its course goes round the circle (`generation.replay.course`); while the page waits, the circle breathes (`ambient: "breathe"`), and unseen it rests.

## On the Web

`omui build --web` ([build.mcpp](../build.mcpp)) packs the player, its fonts cut to the page's own text (full faces fetched when text asks), the page's files and the first screen as a document with the sentence as its `h1`. The program carries only the base components its scripts and design steps name; `omui-devtools page split` cuts it in two by what the first screen runs. `site-devtools check site` serves it as Pages does, measures a cold visit against the budget and walks the visitor's path with real clicks.

## Not there

The logo's material and light, the motion between states beyond the default recipes, a second language and the fonts for it on demand.
