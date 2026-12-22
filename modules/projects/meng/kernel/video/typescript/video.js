// "meng/video": a film made in code (D-421): its shots, music and sounds are the values other modules export, held in it.
const held = (one, kind) => {
  if (one === null || typeof one !== "object" || !("kind" in one) || !("value" in one)) return one;
  if (one.kind !== kind) throw new TypeError(`a film's ${kind} is made by ${{ animation: 'animation() of "hanim"', music: 'music() of "meng/audio"', sound: 'sounds() of "meng/audio"' }[kind]}: this is ${one.kind}`);
  return one.value;
};
const shot = (one) => (one && one.kind === "animation" ? { animation: held(one, "animation") } : { ...one, animation: held(one.animation, "animation") });
export const film = ({ size, cut, from, audio, ...said }) => {
  const value = { ...said };
  if (size) [value.width, value.height] = size;
  if (cut) value.from = { cut: cut.map(shot) };
  else if (from) value.from = "animation" in from ? { animation: held(from.animation, "animation") } : from;
  if (audio) {
    value.audio = { ...audio };
    if (audio.music !== undefined) value.audio.music = held(audio.music, "music");
    if (audio.sounds !== undefined) value.audio.sounds = held(audio.sounds, "sound");
  }
  return { kind: "video", format: "video@1", value };
};
