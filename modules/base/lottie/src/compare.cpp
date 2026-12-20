// mlibs.lottie's comparisons, defaulted here rather than in the interface: a program comparing
// models compiles none of them (and GCC 16.1 stops with an internal error on the inline ones in an
// importer).
module mlibs.lottie;

import std;

namespace mlibs::lottie {

bool operator==(const Extra&, const Extra&) = default;
bool operator==(const Color&, const Color&) = default;
bool operator==(const Bezier&, const Bezier&) = default;
bool operator==(const Easing&, const Easing&) = default;
bool operator==(const GradientProperty&, const GradientProperty&) = default;
bool operator==(const SplitPosition&, const SplitPosition&) = default;
bool operator==(const Transform&, const Transform&) = default;
bool operator==(const Mask&, const Mask&) = default;
bool operator==(const Marker&, const Marker&) = default;
bool operator==(const Slot&, const Slot&) = default;
bool operator==(const Group&, const Group&) = default;
bool operator==(const Path&, const Path&) = default;
bool operator==(const Rectangle&, const Rectangle&) = default;
bool operator==(const Ellipse&, const Ellipse&) = default;
bool operator==(const PolyStar&, const PolyStar&) = default;
bool operator==(const Dash&, const Dash&) = default;
bool operator==(const StrokeStyle&, const StrokeStyle&) = default;
bool operator==(const GradientStyle&, const GradientStyle&) = default;
bool operator==(const Fill&, const Fill&) = default;
bool operator==(const Stroke&, const Stroke&) = default;
bool operator==(const GradientFill&, const GradientFill&) = default;
bool operator==(const GradientStroke&, const GradientStroke&) = default;
bool operator==(const ShapeTransform&, const ShapeTransform&) = default;
bool operator==(const TrimPath&, const TrimPath&) = default;
bool operator==(const UnknownShape&, const UnknownShape&) = default;
bool operator==(const Shape&, const Shape&) = default;
bool operator==(const PrecompositionLayer&, const PrecompositionLayer&) = default;
bool operator==(const SolidLayer&, const SolidLayer&) = default;
bool operator==(const ImageLayer&, const ImageLayer&) = default;
bool operator==(const NullLayer&, const NullLayer&) = default;
bool operator==(const ShapeLayer&, const ShapeLayer&) = default;
bool operator==(const UnknownLayer&, const UnknownLayer&) = default;
bool operator==(const Layer&, const Layer&) = default;
bool operator==(const Precomposition&, const Precomposition&) = default;
bool operator==(const Image&, const Image&) = default;
bool operator==(const UnknownAsset&, const UnknownAsset&) = default;
bool operator==(const Asset&, const Asset&) = default;
bool operator==(const Animation&, const Animation&) = default;
bool operator==(const Repeater&, const Repeater&) = default;
bool operator==(const MergePaths&, const MergePaths&) = default;
bool operator==(const OffsetPath&, const OffsetPath&) = default;
bool operator==(const PuckerBloat&, const PuckerBloat&) = default;
bool operator==(const RoundedCorners&, const RoundedCorners&) = default;
bool operator==(const ZigZag&, const ZigZag&) = default;
bool operator==(const Twist&, const Twist&) = default;
bool operator==(const TextDocument&, const TextDocument&) = default;
bool operator==(const TextKeyframe&, const TextKeyframe&) = default;
bool operator==(const TextLayer&, const TextLayer&) = default;
bool operator==(const EffectValue&, const EffectValue&) = default;
bool operator==(const Effect&, const Effect&) = default;
bool operator==(const Font&, const Font&) = default;
bool operator==(const Beyond&, const Beyond&) = default;

}  // namespace mlibs::lottie
