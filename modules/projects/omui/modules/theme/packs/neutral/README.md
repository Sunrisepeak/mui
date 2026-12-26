# omui.theme.neutral

A theme for tools that show pictures ([`neutral.theme.xdef.ts`](neutral.theme.xdef.ts)): greys without a hue, so a colour judged beside them is seen as it is, and the accent for what is chosen and focused alone. It holds **neutral_light**, **neutral_dark** and **neutral**, the scheme that follows the person's preference between them. A tool lays the compact density over it:

```ts
theme("neutral", "compact");
```

```cpp
import omui.theme.neutral;
(void)omui::themes::add_neutral();
```

Its text holds 4.5:1 against every surface it stands on, and no grey is farther than 8 of 255 from its own grey (`tests/theme/neutral_test.cpp`).
