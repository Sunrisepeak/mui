// "meng/video": a film made in code (D-421): its shots, music and sounds are the values other modules export, held in it.
const makers = { animation: 'animation() of "hanim"', music: 'music() of "meng/audio"', sound: 'sounds() of "meng/audio"' };
const held = (one, kind) => {
  if (one === null || typeof one !== "object" || !("kind" in one) || !("value" in one)) return one;
  if (one.kind !== kind) throw new TypeError(`a film's ${kind} is made by ${makers[kind] ?? `its own module`}: this is ${one.kind}`);
  return one.value;
};
// A source is named by its key: content another module made is held under the key of its kind.
const own = ["seconds", "start", "dissolve", "with"];
const sourced = (one) => Object.fromEntries(Object.entries(one).map(([key, value]) => [key, own.includes(key) ? value : held(value, key)]));
const shot = (one) => (one && one.kind === "animation" && "value" in one ? { animation: held(one, "animation") } : sourced(one));
export const film = ({ size, cut, from, audio, ...said }) => {
  const value = { ...said };
  if (size) [value.width, value.height] = size;
  if (cut) value.from = { cut: cut.map(shot) };
  else if (from) value.from = sourced(from);
  if (audio) {
    value.audio = { ...audio };
    if (audio.music !== undefined) value.audio.music = held(audio.music, "music");
    if (audio.sounds !== undefined) value.audio.sounds = held(audio.sounds, "sound");
  }
  return { kind: "video", format: "video@1", value };
};
