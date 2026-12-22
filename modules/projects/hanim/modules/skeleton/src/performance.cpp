module hanim.skeleton;

import std;
import mlibs.math;
import hanim.core;
import :impl;

namespace hanim::skeleton {

std::size_t Performance::places() const noexcept {
    std::size_t count = 0;
    for (const Reach& reach : reaches) count = std::max<std::size_t>(count, reach.place + 1u);
    for (const Look& look : looks) count = std::max<std::size_t>(count, look.place + 1u);
    return count;
}

Quat turned(const Performance::Turn& turn, double time) noexcept {
    if (turn.keys.empty()) return {};
    const auto next = std::ranges::upper_bound(turn.keys, time, {}, &Performance::Key::time);
    if (next == turn.keys.begin()) return turn.keys.front().turn;
    const Performance::Key& from = *(next - 1);
    if (next == turn.keys.end()) return from.turn;
    return mlibs::math::slerp(from.turn, next->turn, static_cast<float>(from.ease((time - from.time) / (next->time - from.time))));
}

namespace {

// The joints that turn so that `joint` goes somewhere: it and `above` of the ones over it, from the topmost.
std::expected<std::vector<std::uint32_t>, Error> line_to(const Skeleton& skeleton, std::uint32_t joint, std::uint32_t above, std::string_view who) {
    std::vector<std::uint32_t> out{joint};
    for (std::int32_t at = skeleton.parents()[joint]; at >= 0 && out.size() <= above; at = skeleton.parents()[static_cast<std::size_t>(at)]) out.push_back(static_cast<std::uint32_t>(at));
    if (out.size() <= above) return std::unexpected(Error{std::format("{}: {} joints above `{}` asked to turn, and it has {}", who, above, skeleton.names()[joint], out.size() - 1)});
    std::ranges::reverse(out);
    return out;
}

}  // namespace

std::expected<Performer, Error> Performer::make(std::shared_ptr<const Rig> rig, Performance performance) {
    if (!rig) return std::unexpected(Error{"no rig"});
    const Skeleton& skeleton = rig->skeleton;
    const auto refused = [](std::string text) { return std::unexpected(Error{std::move(text)}); };
    double before = -std::numeric_limits<double>::infinity();
    for (std::size_t index = 0; index < performance.plays.size(); ++index) {
        const Performance::Play& play = performance.plays[index];
        if (play.clip >= rig->clips.size()) return refused(std::format("play {}: clip {}: the rig has {}", index, play.clip, rig->clips.size()));
        if (!std::isfinite(play.start) || play.start < before) return refused(std::format("play {}: starts rise", index));
        if (!std::isfinite(play.speed)) return refused(std::format("play {}: its speed is not a number", index));
        if (!(play.fade >= 0) || !std::isfinite(play.fade)) return refused(std::format("play {}: a fade is 0 seconds or more", index));
        if (play.on && *play.on >= skeleton.size()) return refused(std::format("play {}: joint {}: the skeleton has {}", index, *play.on, skeleton.size()));
        if (!(play.mix >= 0 && play.mix <= 1) || !(play.until > play.start)) return refused(std::format("play {}: its mix is 0 to 1, and it is left after it starts", index));
        before = play.start;
    }
    for (std::size_t index = 0; index < performance.turns.size(); ++index) {
        const Performance::Turn& turn = performance.turns[index];
        if (turn.joint >= skeleton.size()) return refused(std::format("turn {}: joint {}: the skeleton has {}", index, turn.joint, skeleton.size()));
        if (turn.keys.empty()) return refused(std::format("turn {}: a joint is turned by one key at least", index));
        double last = -std::numeric_limits<double>::infinity();
        for (const Performance::Key& key : turn.keys) {
            if (!std::isfinite(key.time) || key.time <= last) return refused(std::format("turn {}: keys rise in time", index));
            last = key.time;
        }
    }
    const auto share = [](float value) { return value >= 0 && value <= 1; };
    const auto timed = [](const Performance::When& when) { return when.until > when.start && std::isfinite(when.fade) && when.fade >= 0; };
    std::vector<Chain> chains;
    for (std::size_t index = 0; index < performance.reaches.size(); ++index) {
        const Performance::Reach& reach = performance.reaches[index];
        const std::string who = std::format("reach {}", index);
        if (reach.joint >= skeleton.size()) return refused(std::format("{}: joint {}: the skeleton has {}", who, reach.joint, skeleton.size()));
        if (reach.bends < 1 || reach.bends >= Chain::most) return refused(std::format("{}: 1 to {} joints turn", who, Chain::most - 1));
        if (!share(reach.mix)) return refused(std::format("{}: its mix is 0 to 1", who));
        if (!timed(reach.when)) return refused(std::format("{}: it ends after it starts, its fade 0 s or longer", who));
        auto joints = line_to(skeleton, reach.joint, reach.bends, who);
        if (!joints) return std::unexpected(std::move(joints.error()));
        chains.push_back({.joints = std::move(*joints)});
    }
    // What it holds itself is where its hand is: neither the reach to it nor a later one may move what holds it.
    const auto moves = [&](std::size_t from, std::uint32_t holder) {
        for (std::size_t index = from; index < chains.size(); ++index) {
            const std::uint32_t top = chains[index].joints.front();
            if (holder == top || below(skeleton, holder, top)) return true;
        }
        return false;
    };
    for (std::size_t index = 0; index < performance.reaches.size(); ++index) {
        const Performance::Reach& reach = performance.reaches[index];
        if (!reach.own) continue;
        if (reach.own->joint >= skeleton.size()) return refused(std::format("reach {}: it holds by no joint of the skeleton", index));
        if (moves(index, reach.own->joint))
            return refused(std::format("reach {}: it reaches for what `{}` holds and moves `{}` doing it (or a reach after it does): reach with the other hand, or write it after the reaches that move the holding one",
                                       index, skeleton.names()[reach.own->joint], skeleton.names()[reach.own->joint]));
    }
    std::vector<skeleton::Look> eyes;
    for (std::size_t index = 0; index < performance.looks.size(); ++index) {
        const Performance::Look& look = performance.looks[index];
        const std::string who = std::format("look {}", index);
        if (look.joint >= skeleton.size()) return refused(std::format("{}: joint {}: the skeleton has {}", who, look.joint, skeleton.size()));
        if (look.shared < 1 || !share(look.mix) || !(look.most >= 0)) return refused(std::format("{}: 1 joint or more turns, its mix is 0 to 1, and it turns 0 radians or more", who));
        if (!timed(look.when)) return refused(std::format("{}: it ends after it starts, its fade 0 s or longer", who));
        if (mlibs::math::length(look.facing) < 1e-6f) return refused(std::format("{}: it faces some way", who));
        auto joints = line_to(skeleton, look.joint, look.shared - 1, who);
        if (!joints) return std::unexpected(std::move(joints.error()));
        // The way it looks at rest, in its own space.
        const Quat rest = at(skeleton, skeleton.rest(), static_cast<std::int32_t>(look.joint)).turned;
        eyes.push_back({.joints = std::move(*joints), .facing = rotate(conjugate(rest), mlibs::math::normalized(look.facing)), .most = look.most});
    }
    std::optional<Way> way;
    if (performance.going) {
        auto planned = Way::plan(*rig, *performance.going);
        if (!planned) return std::unexpected(std::move(planned.error()));
        way = std::move(*planned);
    }
    Performer made(std::move(rig), std::move(performance));
    made.way_ = std::move(way);
    for (std::uint32_t index = 0; index < made.performance_.plays.size(); ++index) {
        const Performance::Play& play = made.performance_.plays[index];
        if (!play.on) {
            made.base_.push_back(index);
        } else {
            made.over_.push_back(index);
            made.masks_.push_back(made.rig_->skeleton.mask(*play.on));
        }
    }
    made.chains_ = std::move(chains);
    made.eyes_ = std::move(eyes);
    made.pose(0);
    return made;
}

Performer::Performer(std::shared_ptr<const Rig> rig, Performance performance) : rig_(std::move(rig)), performance_(std::move(performance)) {
    const std::size_t joints = rig_->skeleton.size();
    pose_.resize(joints), other_.resize(joints), room_.resize(joints), weights_.resize(joints), model_.resize(joints), skin_.resize(joints);
    apart_.resize(performance_.reaches.size()), unseen_.resize(performance_.looks.size()), held_.resize(performance_.looks.size());
}

void Performer::sample(const Performance::Play& play, double time, std::span<Transform> out) const noexcept {
    const Clip& clip = rig_->clips[play.clip];
    double at = std::max(0.0, time - play.start) * play.speed;
    const double length = clip.duration;
    if (play.loop && length > 0) {
        at = std::fmod(at, length);
        if (at < 0) at += length;
    } else {
        at = play.speed < 0 ? std::max(0.0, length + at) : std::min(at, length);
    }
    hanim::skeleton::sample(clip, rig_->skeleton, static_cast<float>(at), out);
}

void Performer::pose(double time, std::span<const Vec3> places) {
    const Skeleton& skeleton = rig_->skeleton;
    // What plays on the whole: from the last one whose fade is over, each one after it mixed over what is there.
    const std::vector<Performance::Play>& plays = performance_.plays;
    if (base_.empty()) {
        std::ranges::copy(skeleton.rest(), pose_.begin());
    } else {
        std::size_t last = 0;
        while (last + 1 < base_.size() && plays[base_[last + 1]].start <= time) ++last;
        std::size_t first = last;
        while (first > 0 && time - plays[base_[first]].start < plays[base_[first]].fade) --first;
        sample(plays[base_[first]], time, pose_);
        for (std::size_t index = first + 1; index <= last; ++index) {
            const Performance::Play& play = plays[base_[index]];
            sample(play, time, other_);
            hanim::skeleton::blend(pose_, other_, static_cast<float>(play.ease((time - play.start) / play.fade)), pose_);
        }
    }
    // Where it goes, its gaits take the place of how it stands.
    if (way_) {
        if (const float going = way_->moving(time); going > 0) {
            way_->sample(*rig_, time, other_, room_);
            hanim::skeleton::blend(pose_, other_, going, pose_);
        }
    }
    // Then what plays on a part of it.
    for (std::size_t index = 0; index < over_.size(); ++index) {
        const Performance::Play& play = plays[over_[index]];
        const auto along = [&](double since) { return play.fade > 0 ? std::clamp(since / play.fade, 0.0, 1.0) : since >= 0 ? 1.0 : 0.0; };
        const float share = play.mix * static_cast<float>(play.ease(along(time - play.start)) * (1 - (std::isfinite(play.until) ? play.ease(along(time - play.until)) : 0.0)));
        if (!(share > 0)) continue;
        sample(play, time, other_);
        for (std::size_t joint = 0; joint < weights_.size(); ++joint) weights_[joint] = masks_[index][joint] * share;
        hanim::skeleton::blend(pose_, other_, std::span<const float>(weights_), pose_);
    }
    // And its feet where the way has them.
    if (way_) way_->plant(skeleton, time, pose_);
    for (const Performance::Turn& turn : performance_.turns) pose_[turn.joint].rotation = mlibs::math::normalized(pose_[turn.joint].rotation * turned(turn, time));
    // What it holds and looks at is where the reaches leave it: made once on a copy before anything looks.
    if (std::ranges::any_of(performance_.looks, [](const Performance::Look& look) { return look.own.has_value(); })) {
        std::ranges::copy(pose_, room_.begin());
        reaching(time, places, room_);
        hanim::skeleton::model(skeleton, room_, model_);
        for (std::size_t index = 0; index < eyes_.size(); ++index)
            if (const auto& own = performance_.looks[index].own) held_[index] = mlibs::math::point(model_[own->joint], own->plus);
    }
    for (std::size_t index = 0; index < eyes_.size(); ++index) {
        const Performance::Look& look = performance_.looks[index];
        const bool seen = look.own || look.place < places.size();
        unseen_[index] = seen ? hanim::skeleton::look(skeleton, pose_, eyes_[index], look.own ? held_[index] : places[look.place], look.mix * look.when.share(time)) : 0.0f;
    }
    reaching(time, places, pose_);
    hanim::skeleton::model(skeleton, pose_, model_);
    hanim::skeleton::skin(skeleton, model_, skin_);
    // How far each ended from where it was asked to be: said of the pose as it is, all of them made.
    for (std::size_t index = 0; index < chains_.size(); ++index) {
        const Performance::Reach& reach = performance_.reaches[index];
        if (!reach.own && reach.place >= places.size()) continue;
        const Vec3 asked = reach.own ? mlibs::math::point(model_[reach.own->joint], reach.own->plus) : places[reach.place];
        apart_[index] = mlibs::math::length(asked - Vec3{model_[reach.joint].at(3, 0), model_[reach.joint].at(3, 1), model_[reach.joint].at(3, 2)});
    }
}

void Performer::reaching(double time, std::span<const Vec3> places, std::span<Transform> pose) {
    const Skeleton& skeleton = rig_->skeleton;
    for (std::size_t index = 0; index < chains_.size(); ++index) {
        const Performance::Reach& reach = performance_.reaches[index];
        const std::vector<std::uint32_t>& joints = chains_[index].joints;
        if (!reach.own && reach.place >= places.size()) {
            apart_[index] = 0;
            continue;
        }
        const Vec3 target = reach.own ? mlibs::math::point(at(skeleton, pose, static_cast<std::int32_t>(reach.own->joint)).matrix, reach.own->plus) : places[reach.place];
        if (reach.bends == 2) {
            // A limb: exact, by the law of cosines.
            static_cast<void>(hanim::skeleton::reach(skeleton, pose, Limb{.root = joints[0], .middle = joints[1], .end = joints[2], .pole = reach.pole}, target, reach.mix * reach.when.share(time)));
        } else {
            static_cast<void>(hanim::skeleton::reach(skeleton, pose, chains_[index], target, reach.mix * reach.when.share(time)));
        }
    }
}

}  // namespace hanim::skeleton
