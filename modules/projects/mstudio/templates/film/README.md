# {{name}}

A film made in code. Every source file is code or data: what runs is in `src/`, material is in `assets/`, tables and texts are in `data/`, and `out/` is made from them.

```sh
mstudio check            # every entry read, every problem at its place
mstudio render           # out/film.webm
mstudio open             # the workbench on it
```

| File | |
|---|---|
| `src/film.ts` | the cut: the shots in order, what is heard and when |
| `src/shots/` | one module a shot |
| `src/sounds.ts` | the sounds, made of waves and envelopes |
