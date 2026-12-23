// Neutral: greys without a hue, for tools that show pictures — a colour judged beside them is seen as it is — and the
// accent for what is chosen and focused alone. Light, dark, and the scheme that follows the person's preference between
// them; a tool lays `compact` over it (`theme("neutral", "compact")`).

import { defineTheme } from "omui/define";

export default defineTheme({
  neutral_light: {
    doc: "Neutral, light: greys without a hue, white surfaces.",
    extends: "light",

    colors: {
      background: "#e4e4e7",
      surface: "#fcfcfd",
      surface_variant: "#f1f1f3",
      surface_pressed: "#e3e3e7",
      text: "#1d1d20",
      text_muted: "#65656d",
      text_disabled: "#a3a3ab",
      border: "#dcdce0",
      border_strong: "#b6b6bd",
      accent_subtle: "#e5e6fd",
      bar: "#f1f1f3",
      tab_lens: "#ffffff",
      track: "#dfdfe3",
      tooltip: "#1d1d20",
      on_tooltip: "#f4f4f6",
      ghost: "#3b3b41",
    },

    spacing: { split: 1 },  // areas stand edge to edge, a seam between them
  },

  neutral_dark: {
    doc: "Neutral, dark: greys without a hue, dark surfaces.",
    extends: "dark",

    colors: {
      background: "#111113",
      surface: "#1b1b1e",
      surface_variant: "#26262a",
      surface_pressed: "#34343a",
      text: "#e6e6e9",
      text_muted: "#9a9aa2",
      text_disabled: "#5c5c64",
      border: "#2f2f34",
      border_strong: "#4b4b53",
      accent: "#8f94fb",
      accent_hover: "#7b80f5",
      accent_pressed: "#666bee",
      on_accent: "#111113",
      accent_subtle: "#2d2e55",
      bar: "#26262a",
      tab_lens: "#3b3b42",
      track: "#3b3b42",
      thumb: "#e6e6e9",
      tooltip: "#e6e6e9",
      on_tooltip: "#111113",
      ghost: "#c9c9cf",
    },

    spacing: { split: 1 },
  },

  neutral: {
    doc: "Neutral, light or dark as the person prefers.",
    scheme: { light: "neutral_light", dark: "neutral_dark" },
  },
});
