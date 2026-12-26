// Colours as numbers: sRGB text to linear light and back, OKLCH (a hue that stays while the lightness moves), and the
// contrast of two as WCAG 2.2 defines it.
export type Rgb = [number, number, number]; // linear light, 0 to 1

export function parse(text: string): Rgb {
  const found = /^#([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})(?:[0-9a-f]{2})?$/i.exec(text ?? "");
  if (!found) throw new Error(`\`${text}\` is no colour: #rrggbb`);
  return [1, 2, 3].map((part) => {
    const value = parseInt(found[part], 16) / 255;
    return value <= 0.04045 ? value / 12.92 : ((value + 0.055) / 1.055) ** 2.4;
  }) as Rgb;
}

export function write(colour: Rgb): string {
  const part = (value: number) => {
    const bounded = Math.min(1, Math.max(0, value));
    const coded = bounded <= 0.0031308 ? bounded * 12.92 : 1.055 * bounded ** (1 / 2.4) - 0.055;
    return Math.round(coded * 255).toString(16).padStart(2, "0");
  };
  return `#${colour.map(part).join("")}`;
}

export const luminance = ([red, green, blue]: Rgb): number => 0.2126 * red + 0.7152 * green + 0.0722 * blue;

export function contrast(ink: Rgb, paper: Rgb): number {
  const [light, dark] = [luminance(ink), luminance(paper)].sort((one, other) => other - one);
  return (light + 0.05) / (dark + 0.05);
}

// OKLCH (Björn Ottosson, 2020): lightness, colourfulness, hue.
export function toOklch([red, green, blue]: Rgb): Rgb {
  const long = Math.cbrt(0.4122214708 * red + 0.5363325363 * green + 0.0514459929 * blue);
  const medium = Math.cbrt(0.2119034982 * red + 0.6806995451 * green + 0.1073969566 * blue);
  const short = Math.cbrt(0.0883024619 * red + 0.2817188376 * green + 0.6299787005 * blue);
  const along = 1.9779984951 * long - 2.428592205 * medium + 0.4505937099 * short;
  const across = 0.0259040371 * long + 0.7827717662 * medium - 0.808675766 * short;
  return [0.2104542553 * long + 0.793617785 * medium - 0.0040720468 * short, Math.hypot(along, across), Math.atan2(across, along)];
}

export function fromOklch([lightness, colourfulness, hue]: Rgb): Rgb {
  const along = colourfulness * Math.cos(hue), across = colourfulness * Math.sin(hue);
  const long = (lightness + 0.3963377774 * along + 0.2158037573 * across) ** 3;
  const medium = (lightness - 0.1055613458 * along - 0.0638541728 * across) ** 3;
  const short = (lightness - 0.0894841775 * along - 1.291485548 * across) ** 3;
  return [
    4.0767416621 * long - 3.3077115913 * medium + 0.2309699292 * short,
    -1.2684380046 * long + 2.6097574011 * medium - 0.3413193965 * short,
    -0.0041960863 * long - 0.7034186147 * medium + 1.707614701 * short,
  ];
}

// The nearest ink of the same hue that has the contrast on the paper, as written (#rrggbb): darker or lighter,
// whichever moves the lightness less; none when neither reaches it.
export function nearest(ink: Rgb, paper: Rgb, ratio: number): string | null {
  const [lightness, colourfulness, hue] = toOklch(ink);
  const enough = (at: number) => contrast(parse(write(fromOklch([at, colourfulness, hue]))), paper) >= ratio;
  if (enough(lightness)) return write(ink);
  const found: number[] = [];
  for (const end of [0, 1]) {
    if (!enough(end)) continue;
    let near = lightness, far = end;
    for (let step = 0; step < 24; ++step) {
      const middle = (near + far) / 2;
      if (enough(middle)) far = middle;
      else near = middle;
    }
    found.push(far);
  }
  if (found.length === 0) return null;
  found.sort((one, other) => Math.abs(one - lightness) - Math.abs(other - lightness));
  return write(fromOklch([found[0], colourfulness, hue]));
}
