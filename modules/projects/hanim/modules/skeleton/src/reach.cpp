module hanim.skeleton;

import std;
import :impl;

namespace hanim::skeleton {

namespace {

// A joint turned by `by`, a rotation in the model's space, where its parent is turned as `above`.
void turn(Transform& joint, const Quat& above, const Quat& by) noexcept {
    joint.rotation = mlibs::math::normalized(conjugate(above) * (by * (above * joint.rotation)));
}
// A direction square to `along`.
Vec3 square_to(Vec3 along) noexcept {
    const Vec3 other = std::abs(along.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    return mlibs::math::normalized(cross(along, other));
}

}  // namespace

float reach(const Skeleton& skeleton, std::span<Transform> pose, const Limb& limb, Vec3 target, float weight, std::optional<Quat> turned) {
    if (!below(skeleton, limb.middle, limb.root) || !below(skeleton, limb.end, limb.middle)) return std::numeric_limits<float>::infinity();
    const At was = at(skeleton, pose, static_cast<std::int32_t>(limb.end));
    const Vec3 goal = weight >= 1 ? target : mlibs::math::mix(was.place(), target, std::max(weight, 0.0f));
    const Quat kept = turned ? (weight >= 1 ? *turned : mlibs::math::slerp(was.turned, *turned, std::max(weight, 0.0f))) : was.turned;
    float off = mlibs::math::length(goal - was.place());
    // Exact at once where every scale is even; a limb scaled one way and not another comes closer each time.
    for (int round = 0; round < 8 && off > 1e-6f; ++round) {
        const At root = at(skeleton, pose, static_cast<std::int32_t>(limb.root)), middle = at(skeleton, pose, static_cast<std::int32_t>(limb.middle)),
                 end = at(skeleton, pose, static_cast<std::int32_t>(limb.end));
        const Vec3 upper = root.place() - middle.place(), lower = end.place() - middle.place();
        const double long_upper = mlibs::math::length(upper), long_lower = mlibs::math::length(lower);
        if (!(long_upper > 0) || !(long_lower > 0)) break;
        const double far = std::clamp<double>(mlibs::math::length(goal - root.place()), std::abs(long_upper - long_lower), long_upper + long_lower);
        // The angle at the middle, now and with the end so far from the root.
        const Vec3 across = cross(upper, lower);
        const double now = mlibs::math::det::atan2(mlibs::math::length(across), dot(upper, lower));
        const double cosine = std::clamp((long_upper * long_upper + long_lower * long_lower - far * far) / (2 * long_upper * long_lower), -1.0, 1.0);
        const double wanted = mlibs::math::det::acos(cosine);
        // Bent about the way it is bent; a straight one, so that its middle goes toward the pole.
        Vec3 about = mlibs::math::normalized(across);
        if (mlibs::math::length(across) < 1e-4 * long_upper * long_lower) {
            const Vec3 along = mlibs::math::normalized(end.place() - root.place());
            about = mlibs::math::normalized(cross(along, limb.pole));
            if (about == Vec3{}) about = square_to(along);
        }
        const Quat bent = Quat::about(about, static_cast<float>(wanted - now));
        turn(pose[limb.middle], at(skeleton, pose, parent_of(skeleton, limb.middle)).turned, bent);
        const Vec3 reached = at(skeleton, pose, static_cast<std::int32_t>(limb.end)).place();
        turn(pose[limb.root], at(skeleton, pose, parent_of(skeleton, limb.root)).turned, mlibs::math::between(reached - root.place(), goal - root.place()));
        const float left = mlibs::math::length(goal - at(skeleton, pose, static_cast<std::int32_t>(limb.end)).place());
        const bool closer = left < off * 0.5f;
        off = left;
        if (!closer && round > 0) break;
    }
    pose[limb.end].rotation = mlibs::math::normalized(conjugate(at(skeleton, pose, parent_of(skeleton, limb.end)).turned) * kept);
    return off;
}

float reach(const Skeleton& skeleton, std::span<Transform> pose, const Chain& chain, Vec3 target, float weight) {
    const std::size_t count = chain.joints.size();
    if (count < 2 || count > Chain::most) return std::numeric_limits<float>::infinity();
    for (std::size_t index = 1; index < count; ++index)
        if (!below(skeleton, chain.joints[index], chain.joints[index - 1])) return std::numeric_limits<float>::infinity();
    std::array<Vec3, Chain::most> kept_places{};
    std::array<float, Chain::most> lengths{};
    const std::span<Vec3> places(kept_places.data(), count);
    for (std::size_t index = 0; index < count; ++index) places[index] = at(skeleton, pose, static_cast<std::int32_t>(chain.joints[index])).place();
    const Quat kept = at(skeleton, pose, static_cast<std::int32_t>(chain.joints.back())).turned;
    const Vec3 goal = weight >= 1 ? target : mlibs::math::mix(places.back(), target, std::max(weight, 0.0f)), root = places.front();
    float whole = 0;
    for (std::size_t index = 0; index + 1 < count; ++index) lengths[index] = mlibs::math::length(places[index + 1] - places[index]), whole += lengths[index];
    const Vec3 way = goal - root;
    if (mlibs::math::length(way) >= whole) {
        // Out of reach: straight toward it.
        const Vec3 along = mlibs::math::normalized(way);
        for (std::size_t index = 0; index + 1 < count; ++index) places[index + 1] = places[index] + along * lengths[index];
    } else {
        // In a line with what it is to reach, it could only fold on itself: its joints set a little aside.
        const Vec3 along = mlibs::math::normalized(places.back() - root);
        bool straight = true;
        for (std::size_t index = 1; index < count && straight; ++index) straight = mlibs::math::length(cross(places[index] - root, along)) < 1e-4f * whole;
        straight = straight && mlibs::math::length(cross(way, along)) < 1e-4f * whole;
        if (straight) {
            const Vec3 aside = square_to(along) * (0.05f * whole);
            for (std::size_t index = 1; index + 1 < count; ++index) places[index] = places[index] + aside;
        }
        for (std::uint32_t round = 0; round < chain.rounds && mlibs::math::length(places.back() - goal) > chain.within * 0.1f; ++round) {
            places.back() = goal;
            for (std::size_t index = count - 1; index-- > 0;) places[index] = places[index + 1] + mlibs::math::normalized(places[index] - places[index + 1]) * lengths[index];
            places.front() = root;
            for (std::size_t index = 0; index + 1 < count; ++index) places[index + 1] = places[index] + mlibs::math::normalized(places[index + 1] - places[index]) * lengths[index];
        }
    }
    // Each joint turned so the next is where it was put.
    for (std::size_t index = 0; index + 1 < count; ++index) {
        const Vec3 here = at(skeleton, pose, static_cast<std::int32_t>(chain.joints[index])).place(), next = at(skeleton, pose, static_cast<std::int32_t>(chain.joints[index + 1])).place();
        turn(pose[chain.joints[index]], at(skeleton, pose, parent_of(skeleton, chain.joints[index])).turned, mlibs::math::between(next - here, places[index + 1] - here));
    }
    const std::uint32_t end = chain.joints.back();
    const float off = mlibs::math::length(goal - at(skeleton, pose, static_cast<std::int32_t>(end)).place());
    pose[end].rotation = mlibs::math::normalized(conjugate(at(skeleton, pose, parent_of(skeleton, end)).turned) * kept);
    return off;
}

float look(const Skeleton& skeleton, std::span<Transform> pose, const Look& look, Vec3 target, float weight) {
    if (look.joints.empty() || look.joints.back() >= skeleton.size()) return std::numeric_limits<float>::infinity();
    for (std::size_t index = 1; index < look.joints.size(); ++index)
        if (!below(skeleton, look.joints[index], look.joints[index - 1])) return std::numeric_limits<float>::infinity();
    const auto last = static_cast<std::int32_t>(look.joints.back());
    // Where the pose has it look: what it may turn from.
    const Vec3 from = rotate(at(skeleton, pose, last).turned, mlibs::math::normalized(look.facing));
    float left = 0;
    for (std::size_t index = 0; index < look.joints.size(); ++index) {
        const At eye = at(skeleton, pose, last);
        const Vec3 toward = mlibs::math::normalized(target - eye.place());
        if (toward == Vec3{}) return left;
        // The way asked, no further than `most` from the pose's.
        const Vec3 half = mlibs::math::log(mlibs::math::between(from, toward));
        const float asked = 2 * mlibs::math::length(half), turned = std::min(asked * std::clamp(weight, 0.0f, 1.0f), look.most);
        left = std::max(0.0f, asked * std::clamp(weight, 0.0f, 1.0f) - look.most);
        const Vec3 wanted = asked > 0 ? rotate(mlibs::math::exp(half * (turned / asked)), from) : from;
        const Vec3 rest = mlibs::math::log(mlibs::math::between(rotate(eye.turned, mlibs::math::normalized(look.facing)), wanted));
        const std::uint32_t joint = look.joints[index];
        turn(pose[joint], at(skeleton, pose, parent_of(skeleton, joint)).turned, mlibs::math::exp(rest * (1.0f / static_cast<float>(look.joints.size() - index))));
    }
    return left;
}

}  // namespace hanim::skeleton
