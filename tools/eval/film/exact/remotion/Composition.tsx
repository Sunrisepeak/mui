// The two scenes of `mstudio-devtools eval exact`, in a Remotion project's src/:
// npx remotion render src/index.ts disc frames --sequence --image-format=png
import { AbsoluteFill, Composition, interpolate, useCurrentFrame } from "remotion";

const Disc: React.FC = () => {
  const x = interpolate(useCurrentFrame(), [0, 60], [120, 520]);
  return <AbsoluteFill style={{ backgroundColor: "#ffffff" }}><svg width={640} height={360}><circle cx={x} cy={180} r={40} fill="#3366ff" /></svg></AbsoluteFill>;
};
const Needle: React.FC = () => {
  const turn = interpolate(useCurrentFrame(), [0, 60], [0, 90]);
  return <AbsoluteFill style={{ backgroundColor: "#ffffff" }}><svg width={640} height={360}><rect x={200} y={179} width={240} height={2} fill="#111111" transform={`rotate(${turn} 320 180)`} /></svg></AbsoluteFill>;
};
export const MyComposition = () => (
  <>
    <Composition id="disc" component={Disc} durationInFrames={60} fps={30} width={640} height={360} />
    <Composition id="needle" component={Needle} durationInFrames={60} fps={30} width={640} height={360} />
  </>
);
