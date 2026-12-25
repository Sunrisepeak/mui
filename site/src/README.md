# The page (`site/src`)

The site's page: the logo, one sentence, the Live Design key and the install, in four states of one picture. It is TypeScript ([main.ts](main.ts)) run by the player, made by an agent in Live Design.

| State | Picture | What it says |
|---|---|---|
| At rest | ![At rest](../media/state-rest.png) | the logo, the sentence and the install; Live Design a quiet key under the logo |
| Live Design | ![Live Design](../media/state-design.png) | the page grown again step by step; the circle is the course of the steps |
| Waiting | ![Waiting](../media/state-waiting.png) | the prompt copied; the circle open and breathing |
| Connected | ![Connected](../media/state-connected.png) | the circle closed around Mui's head, the visitor's agent and its omui beside it |
| Designed by the visitor's agent | ![Designed](../media/state-designed.png) | the agent edits the page's own TypeScript: a name, a mark, eyes that follow the pointer; none of it is in `main.ts` |

```sh
omui-player --manifest site --serve --size 1280x800 --agent-name site
omui agent invoke site page.state '{"state":"waiting"}'
```

The pictures are what `tests/page_test.cpp` draws (1280×800, headless); `omui-devtools media site` copies them in. How the states are driven and drawn, the design's history, the link to a visitor's agent and the Web build are in [docs/page.md](../docs/page.md).
