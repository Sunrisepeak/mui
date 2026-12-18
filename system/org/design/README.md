# The organisation's page

The two boards on the organisation's page — meng's architecture and layers, and each repository's progress — are the views of this application, an omui application in TypeScript.

- `app/main.ts` is the design. It was made in Meng Studio's Live Design: the application ran in the development player (`mstudio-player --manifest . --dev`), an agent sent the designer's operations (`design.begin`, `design.edit` step by step, `design.variants` for the four kinds' colours, `design.commit`), and each step became a commit of the design's history. The history, from what `omui new` writes (`design/start.ts`) to the design, is `design/architecture.replay.xdef.json`.
- `app/progress.ts` is the data: each repository's layer, kind and sentence, its packages by label and its closure checklist, read from the repositories. It is written again as they change; the design is not touched.
- The pictures (`../profile/*.svg`) are the boards captured as vectors through the application's agent endpoint (`mstudio agent capture --node main/architecture --format svg`).

Colours: paper `#faf9f6`, ink `#1e1b4b`; foundation `#475569`, framework `#4f46e5`, engine `#c2410c`, product `#047857`; stable `#15803d`, preview `#2563eb`, experimental `#d97706`.
