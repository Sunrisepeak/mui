import { operation } from "mstudio/plugin";
import { contrast, nearest, parse } from "./colour.ts";

type Pair = { ink: string; paper: string };
// To two places, downwards: 4.499 is not enough for 4.5, and is not said to be 4.5.
const shown = (ratio: number) => Math.floor(ratio * 100) / 100;

operation("contrast.check", ({ ink, paper }: Pair) => {
  const ratio = contrast(parse(ink), parse(paper));
  return { ratio: shown(ratio), text: ratio >= 4.5, large: ratio >= 3, strict: ratio >= 7 };
});

operation("contrast.fix", ({ ink, paper, ratio = 4.5 }: Pair & { ratio?: number }) => {
  if (!(ratio >= 1 && ratio <= 21)) throw new Error(`a contrast is 1 to 21, not ${ratio}`);
  const under = parse(paper);
  const found = nearest(parse(ink), under, ratio);
  if (!found) throw new Error(`no ink of this hue reaches ${ratio} on ${paper}`);
  return { ink: found, ratio: shown(contrast(parse(found), under)), changed: found !== ink.toLowerCase() };
});
