module hanim.studio;

import std;
import mlibs.math;
import mlibs.names;
import hanim.document;
import hanim.skeleton;
import hanim.skeleton.gltf;
import mrender.asset;
import :character;

namespace hanim::studio {

namespace {

mlibs::math::Vec3 vector_of(const Vec3& one) { return {static_cast<float>(one.x), static_cast<float>(one.y), static_cast<float>(one.z)}; }

// A name a file has, or the problem with the nearest it has.
template <class Names>
std::string no_such(std::string_view what, std::string_view name, const Names& names) {
    std::vector<std::string_view> all(names.begin(), names.end());
    std::string out = std::format("the file has no {} `{}`", what, name);
    if (const auto near = mlibs::names::nearest(name, all); !near.empty()) out += ": " + near;
    else if (all.empty()) out += " (it has none)";
    return out;
}

}  // namespace

std::expected<Character, Problems> Character::make(const CharacterSpec& spec, mrender::asset::Imported imported, const std::string& where) {
    Character out;
    Problems problems;
    out.file_ = std::make_unique<mrender::asset::Imported>(std::move(imported));
    auto made = skeleton::gltf::rig(*out.file_);
    if (!made) return std::unexpected(Problems{{where + "/mesh", std::format("no character: {}", made.error().text)}});
    auto bent = skeleton::gltf::Bent::of(*out.file_, *made);
    if (!bent) return std::unexpected(Problems{{where + "/mesh", bent.error().text}});
    out.bent_ = std::move(*bent);
    // What the skin bends, and what hangs on a joint (a hat, a sword): the nearest joint above its node.
    std::map<std::uint32_t, std::uint32_t> joint_of;
    for (std::size_t joint = 0; joint < made->nodes.size(); ++joint) joint_of.emplace(made->nodes[joint], static_cast<std::uint32_t>(joint));
    for (const auto& skinning : out.file_->skinned) out.skinned_.push_back(skinning.instance);
    std::vector<mlibs::math::Mat4> rest(made->rig.skeleton.size());
    skeleton::model(made->rig.skeleton, made->rig.skeleton.rest(), rest);
    for (std::size_t instance = 0; instance < out.file_->placed.size(); ++instance) {
        if (std::ranges::contains(out.skinned_, static_cast<std::uint32_t>(instance))) continue;
        for (auto node = static_cast<std::int32_t>(out.file_->placed[instance].node); node >= 0; node = out.file_->nodes[static_cast<std::size_t>(node)].parent)
            if (const auto found = joint_of.find(static_cast<std::uint32_t>(node)); found != joint_of.end()) {
                if (const auto back = mlibs::math::inverse(rest[found->second])) out.carried_.push_back({static_cast<std::uint32_t>(instance), found->second, *back * out.file_->instances[instance].world});
                break;
            }
    }
    // The document's names made the rig's numbers.
    const auto rig = std::make_shared<const skeleton::Rig>(std::move(made->rig));
    skeleton::Performance does;
    const std::string at = where + "/character";
    const auto joint = [&](const std::string& name, const std::string& place) -> std::uint32_t {
        if (const auto found = rig->skeleton.find(name)) return *found;
        problems.push_back({place + "/joint", no_such("joint", name, rig->skeleton.names())});
        return 0;
    };
    const auto each = [&](std::string_view list, const auto& items, const auto& read) {
        for (std::size_t index = 0; index < items.size(); ++index) read(items[index], std::format("{}/{}/{}", at, list, index));
    };
    each("plays", spec.plays, [&](const CharacterSpec::Play& play, const std::string& place) {
        const auto clip = rig->clip(play.clip);
        if (!clip) problems.push_back({place + "/clip", no_such("clip", play.clip, rig->clips | std::views::transform(&skeleton::Clip::name))});
        does.plays.push_back({.clip = clip.value_or(0), .start = play.start, .speed = play.speed, .loop = play.loop, .fade = play.fade});
    });
    each("turns", spec.turns, [&](const CharacterSpec::Turn& turn, const std::string& place) {
        skeleton::Performance::Turn keyed{.joint = joint(turn.joint, place), .keys = {}};
        for (const CharacterSpec::Key& key : turn.keys) keyed.keys.push_back({key.time, key.to, key.ease.empty() ? ease::linear : parse_ease(key.ease).value_or(ease::linear)});
        does.turns.push_back(std::move(keyed));
    });
    const auto when_of = [](const auto& one) {
        skeleton::Performance::When when{.fade = one.fade};
        if (one.start) when.start = *one.start;
        if (one.until) when.until = *one.until;
        return when;
    };
    each("looks", spec.looks, [&](const CharacterSpec::Look& look, const std::string& place) {
        does.looks.push_back({.joint = joint(look.joint, place), .shared = static_cast<std::uint32_t>(look.joints), .place = static_cast<std::uint32_t>(out.goals_.size()),
                              .mix = static_cast<float>(look.mix), .most = static_cast<float>(look.most), .facing = vector_of(look.facing), .when = when_of(look)});
        out.goals_.push_back(look.at);
    });
    each("reaches", spec.reaches, [&](const CharacterSpec::Reach& reach, const std::string& place) {
        does.reaches.push_back({.joint = joint(reach.joint, place), .bends = static_cast<std::uint32_t>(reach.joints), .place = static_cast<std::uint32_t>(out.goals_.size()),
                                .mix = static_cast<float>(reach.mix), .pole = vector_of(reach.pole), .when = when_of(reach)});
        out.goals_.push_back(reach.to);
    });
    if (!problems.empty()) return std::unexpected(std::move(problems));
    auto performer = skeleton::Performer::make(rig, std::move(does));
    if (!performer) return std::unexpected(Problems{{where + "/character", performer.error().text}});
    out.performer_.emplace(std::move(*performer));
    return out;
}

}  // namespace hanim::studio
