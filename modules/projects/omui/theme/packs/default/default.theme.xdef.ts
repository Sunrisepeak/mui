// openmui's default theme: calm slate surfaces and an indigo accent, light
// and dark, the scheme that follows the person's preference between them,
// and the reduced-motion overlay every program offers. These are
// the runtime's built-in tokens (omui::Theme::light / dark_theme) as data:
// the package's test holds the two equal.

import { defineTheme } from "omui/define";

export default defineTheme({
  light: {
    doc: "Light: slate surfaces, an indigo accent.",
    dark: false,
    corner_smoothing: 0.6,

    colors: {
      background: "#f8fafc",
      surface: "#ffffff",
      surface_variant: "#f1f5f9",
      surface_pressed: "#e2e8f0",
      text: "#0f172a",
      text_muted: "#64748b",
      text_disabled: "#94a3b8",
      border: "#cbd5e1",
      border_strong: "#94a3b8",
      seam: "#cbd5e1",
      accent: "#4f46e5",
      accent_hover: "#4338ca",
      accent_pressed: "#3730a3",
      on_accent: "#ffffff",
      accent_subtle: "#e0e7ff",
      bar: "#f1f5f9",
      tab_lens: "#ffffff",
      focus: "#6366f1 / 0.55",
      danger: "#dc2626",
      on_danger: "#ffffff",
      success: "#16a34a",
      warning: "#d97706",
      selection: "#6366f1 / 0.25",
      scrim: "#0f172a / 0.45",
      track: "#e2e8f0",
      thumb: "#ffffff",
      tooltip: "#0f172a",
      on_tooltip: "#f8fafc",
      // A theme may add `ghost`: a ghost button's text (neutral's); without it, `accent`.
    },

    text: {
      display: { size: 40, weight: 700, line_height: 1.15, letter_spacing: -0.5, families: ["Inter"] },
      title: { size: 28, weight: 650, line_height: 1.2, letter_spacing: -0.3, families: ["Inter"] },
      heading: { size: 20, weight: 600, line_height: 1.3, letter_spacing: -0.1, families: ["Inter"] },
      body: { size: 15, weight: 400, line_height: 1.45, letter_spacing: 0, families: ["Inter"] },
      label: { size: 14, weight: 500, line_height: 1.3, letter_spacing: 0, families: ["Inter"] },
      caption: { size: 12, weight: 400, line_height: 1.35, letter_spacing: 0.1, families: ["Inter"] },
      figures: { size: 12, weight: 400, line_height: 1.35, letter_spacing: 0, families: ["Inter"], tabular: true },  // a number that changes where it stands
      code: { size: 13, weight: 400, line_height: 1.5, letter_spacing: 0, families: ["JetBrains Mono"] },
    },

    spacing: {
      none: 0,
      xs: 4,
      s: 8,
      m: 12,
      l: 16,
      xl: 24,
      xxl: 32,
      // A switch's thumb, pressed, stretches by this towards where it will go (as iOS does).
      switch_press_stretch: 6,
      // A switch's track and the thumb's inset in it (a style pack sets its platform's).
      switch_width: 40,
      switch_height: 22,
      switch_thumb_inset: 2,
      // A theme may add `split`: the room between a split view's panes (neutral's seam); without it, 8.
    },

    radius: {
      none: 0,
      small: 4,
      medium: 8,
      large: 12,
      xl: 16,
      full: 9999,
      // A pack may add `button`: buttons' corners apart from other controls' (Material's pill); without it, `medium`.
    },

    shadows: {
      // In two layers (site plan §3.3): under the key light's shadow a faint ambient
      // one hugging the edge. Controls' depth by state: lifted under the pointer,
      // tighter pressed; an accent control's shadow takes a little of its colour.
      sm: { x: 0, y: 1, blur: 2, spread: 0, color: "#0f172a / 0.06", ambient: { x: 0, y: 0, blur: 1, spread: 0.5, color: "#0f172a / 0.06" } },
      md: { x: 0, y: 4, blur: 10, spread: -2, color: "#0f172a / 0.1", ambient: { x: 0, y: 1, blur: 3, spread: 0, color: "#0f172a / 0.06" } },
      lg: { x: 0, y: 14, blur: 32, spread: -6, color: "#0f172a / 0.16", ambient: { x: 0, y: 2, blur: 6, spread: 0, color: "#0f172a / 0.07" } },
      control: { x: 0, y: 1, blur: 2, spread: 0, color: "#0f172a / 0.06", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.08" } },
      "control:hovered": { x: 0, y: 3, blur: 6, spread: -1, color: "#0f172a / 0.09", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.08" } },
      "control:pressed": { x: 0, y: 0.5, blur: 1, spread: 0, color: "#0f172a / 0.08", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.08" } },
      control_accent: { x: 0, y: 2, blur: 4, spread: -1, color: "#0f172a / 0.22", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "control_accent:hovered": { x: 0, y: 5, blur: 10, spread: -2, color: "#0f172a / 0.28", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "control_accent:pressed": { x: 0, y: 1, blur: 1.5, spread: 0, color: "#0f172a / 0.22", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      thumb: { x: 0, y: 1.5, blur: 3, spread: 0, color: "#0f172a / 0.16", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "thumb:hovered": { x: 0, y: 2.5, blur: 6, spread: 0, color: "#0f172a / 0.18", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "thumb:pressed": { x: 0, y: 0.5, blur: 1.5, spread: 0, color: "#0f172a / 0.18", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      switch_thumb: { x: 0, y: 1.5, blur: 3, spread: 0, color: "#0f172a / 0.16", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "switch_thumb:hovered": { x: 0, y: 2, blur: 5, spread: 0, color: "#0f172a / 0.18", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      "switch_thumb:pressed": { x: 0, y: 0.5, blur: 1.5, spread: 0, color: "#0f172a / 0.18", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#0f172a / 0.1" } },
      // The state's halo round a switch's thumb, a checkbox, a slider's thumb, in the control's own colour
      // (tint 1): under the pointer, and larger and deeper pressed (the checklist's B4 second pass, beside
      // Material 3 in compare-v1).
      "switch_halo:hovered": { x: 0, y: 0, blur: 0, spread: 7, color: "#4f46e5 / 0.08", tint: 1 },
      "switch_halo:pressed": { x: 0, y: 0, blur: 0, spread: 12, color: "#4f46e5 / 0.24", tint: 1 },
      "check_halo:hovered": { x: 0, y: 0, blur: 0, spread: 11, color: "#4f46e5 / 0.08", tint: 1 },
      "check_halo:pressed": { x: 0, y: 0, blur: 0, spread: 11, color: "#4f46e5 / 0.16", tint: 1 },
      "thumb_halo:hovered": { x: 0, y: 0, blur: 0, spread: 7, color: "#4f46e5 / 0.08", tint: 1 },
      "thumb_halo:pressed": { x: 0, y: 0, blur: 0, spread: 12, color: "#4f46e5 / 0.22", tint: 1 },
    },
  },

  dark: {
    doc: "Dark: deep slate surfaces, a lighter indigo accent.",
    extends: "light",
    dark: true,

    colors: {
      background: "#0b1120",
      surface: "#111827",
      surface_variant: "#1f2937",
      surface_pressed: "#374151",
      text: "#f1f5f9",
      text_muted: "#94a3b8",
      text_disabled: "#475569",
      border: "#334155",
      border_strong: "#475569",
      seam: "#334155",
      accent: "#818cf8",
      accent_hover: "#6366f1",
      accent_pressed: "#4f46e5",
      on_accent: "#0b1120",
      accent_subtle: "#312e81",
      bar: "#1f2937",
      tab_lens: "#374151",
      track: "#334155",
      thumb: "#f1f5f9",
      tooltip: "#f1f5f9",
      on_tooltip: "#0b1120",
    },

    // On deep surfaces a shadow is black and stronger (dark mode tuned on its
    // own, not the light theme's inverted).
    shadows: {
      sm: { x: 0, y: 1, blur: 2, spread: 0, color: "#000000 / 0.15", ambient: { x: 0, y: 0, blur: 1, spread: 0.5, color: "#000000 / 0.18" } },
      md: { x: 0, y: 4, blur: 10, spread: -2, color: "#000000 / 0.25", ambient: { x: 0, y: 1, blur: 3, spread: 0, color: "#000000 / 0.18" } },
      lg: { x: 0, y: 14, blur: 32, spread: -6, color: "#000000 / 0.4", ambient: { x: 0, y: 2, blur: 6, spread: 0, color: "#000000 / 0.21" } },
      control: { x: 0, y: 1, blur: 2, spread: 0, color: "#000000 / 0.15", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.24" } },
      "control:hovered": { x: 0, y: 3, blur: 6, spread: -1, color: "#000000 / 0.22", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.24" } },
      "control:pressed": { x: 0, y: 0.5, blur: 1, spread: 0, color: "#000000 / 0.2", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.24" } },
      control_accent: { x: 0, y: 2, blur: 4, spread: -1, color: "#000000 / 0.55", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "control_accent:hovered": { x: 0, y: 5, blur: 10, spread: -2, color: "#000000 / 0.6", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "control_accent:pressed": { x: 0, y: 1, blur: 1.5, spread: 0, color: "#000000 / 0.55", tint: 0.6, ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      thumb: { x: 0, y: 1.5, blur: 3, spread: 0, color: "#000000 / 0.4", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "thumb:hovered": { x: 0, y: 2.5, blur: 6, spread: 0, color: "#000000 / 0.45", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "thumb:pressed": { x: 0, y: 0.5, blur: 1.5, spread: 0, color: "#000000 / 0.45", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      switch_thumb: { x: 0, y: 1.5, blur: 3, spread: 0, color: "#000000 / 0.4", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "switch_thumb:hovered": { x: 0, y: 2, blur: 5, spread: 0, color: "#000000 / 0.45", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
      "switch_thumb:pressed": { x: 0, y: 0.5, blur: 1.5, spread: 0, color: "#000000 / 0.45", ambient: { x: 0, y: 0, blur: 0.5, spread: 0.5, color: "#000000 / 0.3" } },
    },
  },

  // Light or dark as the person prefers (the system's setting, a page's prefers-color-scheme), and the other when
  // that changes: `theme: ["system"]`. An application's own pair is a scheme of its own.
  system: {
    doc: "Light or dark, as the person prefers.",
    scheme: { light: "light", dark: "dark" },
  },

  // docs: reduced-motion
  // The person asked for less motion (spec/registry/motion.json, reduced_motion):
  // every transition shows its target at once, springs settle at once.
  reduced_motion: {
    doc: "Reduced motion: transitions show their targets at once.",
    overlay: true,

    motion: {
      "motion.fast": "motion.instant",
      "motion.normal": "motion.instant",
      "motion.slow": "motion.instant",
      "motion.enter": "motion.instant",
      "motion.exit": "motion.instant",
      "motion.spring.snappy": "motion.instant",
      "motion.spring.gentle": "motion.instant",
      "motion.spring.bouncy": "motion.instant",
    },
  },
  // docs: end
});
