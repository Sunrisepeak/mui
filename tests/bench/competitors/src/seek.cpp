// hanim's side of js/seek.mjs and py/seek.py (EV4): a 3D animation sought to any time, beside
// three.js's AnimationMixer and Blender's Scene.frame_set. A hierarchy of 64 joints, each with a translation, a
// rotation and a scale channel of 121 keys over 4 s (30 a second, linear), sought to 2000 times — in one order, then
// in another — each seek leaving every joint's local transform. What is reported is what a seek costs (microseconds,
// every joint read) and whether a time gives the same bits wherever in a sequence of seeks it is reached. The keys are
// generated here from a fixed sequence and written for the other sides (`--data FILE`), with what hanim leaves at 50
// of the times (`--reference FILE`), so that all evaluate the same animation and say how far apart they are.
//
// A seek here is hanim.skeleton's `sample_raw`, the clip at a time: a pure function of the time, nothing advanced,
// nothing kept between two seeks.
import std;
import mlibs.stats;
import mcpplibs.cmdline;
import hanim.skeleton;
import mlibs.hash;
import mlibs.math;

namespace sk = hanim::skeleton;
using mlibs::math::Quat;
using mlibs::math::Vec3;

namespace {

constexpr std::size_t joints = 64, keys = 121, seeks = 2000;
constexpr float duration = 4.0f, rate = 30.0f;

struct Sequence {
    std::uint64_t state;
    std::uint32_t next() {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<std::uint32_t>(state >> 33);
    }
    // 0 … 1, a float's own.
    float unit() { return static_cast<float>(next() & 0xFFFFFF) / 16777216.0f; }
    float between(float low, float high) { return low + (high - low) * unit(); }
};

struct Data {
    sk::Skeleton skeleton;
    sk::Clip     clip;
    std::vector<float> times;  // the seeks
};

Data make() {
    Sequence random{0x1234'5678'9abc'def1ull};
    std::vector<sk::JointDef> defs;
    for (std::size_t joint = 0; joint < joints; ++joint) defs.push_back({std::format("n{}", joint), joint == 0 ? -1 : static_cast<std::int32_t>((joint - 1) / 2), {}});
    auto skeleton = sk::Skeleton::make(defs);
    sk::Clip clip{.name = "seek", .duration = duration};
    clip.joints.resize(joints);
    for (std::size_t joint = 0; joint < joints; ++joint) {
        sk::JointChannels& channels = clip.joints[joint];
        Quat turn = Quat::about({0, 1, 0}, random.between(0, 6.28f));
        Vec3 at{random.between(-1, 1), random.between(-1, 1), random.between(-1, 1)}, scale{1, 1, 1};
        for (std::size_t key = 0; key < keys; ++key) {
            const float time = static_cast<float>(key) / rate;
            channels.translation.times.push_back(time), channels.rotation.times.push_back(time), channels.scale.times.push_back(time);
            at = {at.x + random.between(-0.05f, 0.05f), at.y + random.between(-0.05f, 0.05f), at.z + random.between(-0.05f, 0.05f)};
            // Small turns from key to key: where a slerp and a normalised mix agree.
            const Vec3 axis{random.between(-1, 1), random.between(-1, 1), random.between(0.1f, 1)};
            turn = mlibs::math::normalized(turn * Quat::about(axis, random.between(-0.1f, 0.1f)));
            scale = {1 + random.between(-0.2f, 0.2f), 1 + random.between(-0.2f, 0.2f), 1 + random.between(-0.2f, 0.2f)};
            channels.translation.values.push_back(at), channels.rotation.values.push_back(turn), channels.scale.values.push_back(scale);
        }
    }
    Data data{std::move(*skeleton), std::move(clip), {}};
    for (std::size_t seek = 0; seek < seeks; ++seek) data.times.push_back(random.between(0, duration));
    return data;
}

// One seek's result as the floats the other sides write: x y z, the rotation x y z w, then the scale, a joint after a joint.
void leave(const Data& data, float time, std::vector<sk::Transform>& pose, std::vector<float>& out) {
    sk::sample_raw(data.clip, data.skeleton, time, pose);
    out.clear();
    for (const sk::Transform& joint : pose)
        for (const float value : {joint.translation.x, joint.translation.y, joint.translation.z, joint.rotation.x, joint.rotation.y, joint.rotation.z, joint.rotation.w, joint.scale.x, joint.scale.y, joint.scale.z})
            out.push_back(value);
}

std::uint64_t digest_of(std::span<const float> values) { return mlibs::hash::fnv1a(std::as_bytes(values)); }

bool write_file(std::string_view path, const std::string& text) { return static_cast<bool>(std::ofstream(std::string(path), std::ios::binary) << text); }

// The data the other sides read: the hierarchy, each joint's three channels and the seeks.
std::string data_text(const Data& data) {
    std::string out = std::format("{{\"joints\":{},\"fps\":{},\"duration\":{},\"parents\":[", joints, static_cast<int>(rate), static_cast<int>(duration));
    for (std::size_t joint = 0; joint < joints; ++joint) out += std::format("{}{}", joint ? "," : "", data.skeleton.parents()[joint]);
    out += "],\"tracks\":[";
    for (std::size_t joint = 0; joint < joints; ++joint) {
        const sk::JointChannels& channels = data.clip.joints[joint];
        out += std::format("{}{{\"joint\":{},\"times\":[", joint ? "," : "", joint);
        for (std::size_t key = 0; key < keys; ++key) out += std::format("{}{:.9g}", key ? "," : "", channels.translation.times[key]);
        out += "],\"translation\":[";
        for (std::size_t key = 0; key < keys; ++key) {
            const Vec3 at = channels.translation.values[key];
            out += std::format("{}{:.9g},{:.9g},{:.9g}", key ? "," : "", at.x, at.y, at.z);
        }
        out += "],\"rotation\":[";
        for (std::size_t key = 0; key < keys; ++key) {
            const Quat turn = channels.rotation.values[key];
            out += std::format("{}{:.9g},{:.9g},{:.9g},{:.9g}", key ? "," : "", turn.x, turn.y, turn.z, turn.w);
        }
        out += "],\"scale\":[";
        for (std::size_t key = 0; key < keys; ++key) {
            const Vec3 scale = channels.scale.values[key];
            out += std::format("{}{:.9g},{:.9g},{:.9g}", key ? "," : "", scale.x, scale.y, scale.z);
        }
        out += "]}";
    }
    out += "],\"seeks\":[";
    for (std::size_t seek = 0; seek < data.times.size(); ++seek) out += std::format("{}{:.9g}", seek ? "," : "", data.times[seek]);
    out += "]}";
    return out;
}

std::string reference_text(const Data& data) {
    std::vector<sk::Transform> pose(joints);
    std::vector<float> values;
    std::string out = "{\"probes\":[";
    for (std::size_t probe = 0; probe < 50; ++probe) {
        const float time = data.times[probe * 40];
        leave(data, time, pose, values);
        out += std::format("{}{{\"time\":{:.9g},\"values\":[", probe ? "," : "", time);
        for (std::size_t index = 0; index < values.size(); ++index) out += std::format("{}{:.9g}", index ? "," : "", values[index]);
        out += "]}";
    }
    return out + "]}";
}

}  // namespace

int main(int argc, char** argv) {
    const auto line = mcpplibs::cmdline::App("omui-bench-seek")
        .description("hanim's side of the three.js and Blender comparison: a 64-joint animation sought to 2000 times, in two orders")
        .option(mcpplibs::cmdline::Option("json").help("the report as JSON"))
        .option(mcpplibs::cmdline::Option("data").takes_value().value_name("FILE").help("write the animation and the times for the other sides"))
        .option(mcpplibs::cmdline::Option("reference").takes_value().value_name("FILE").help("write what hanim leaves at 50 of the times"));
    auto parsed = line.parse(argc, argv);
    if (!parsed) return parsed.error().is_error() ? 2 : 0;
    const Data data = make();
    if ((parsed->value("data") && !write_file(*parsed->value("data"), data_text(data))) ||
        (parsed->value("reference") && !write_file(*parsed->value("reference"), reference_text(data)))) {
        std::println(std::cerr, "the files cannot be written");
        return 1;
    }
    std::vector<std::size_t> in_order(seeks), shuffled(seeks);
    std::iota(in_order.begin(), in_order.end(), std::size_t{0});
    std::iota(shuffled.begin(), shuffled.end(), std::size_t{0});
    std::ranges::sort(shuffled, {}, [](std::size_t index) { return static_cast<std::uint32_t>(index * 2654435761u); });
    std::vector<sk::Transform> pose(joints);
    std::vector<float> values;
    std::vector<double> spent;
    const auto run = [&](std::span<const std::size_t> order) {
        std::vector<std::uint64_t> digests(seeks);
        for (const std::size_t index : order) {
            const auto begun = std::chrono::steady_clock::now();
            leave(data, data.times[index], pose, values);
            spent.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begun).count());
            digests[index] = digest_of(values);
        }
        return digests;
    };
    run(in_order);  // warm up
    spent.clear();
    const auto first = run(in_order), other = run(shuffled);
    const bool same = first == other;
    std::ranges::sort(spent);
    const double median = mlibs::stats::quantile(spent, 0.5), p95 = mlibs::stats::quantile(spent, 0.95);
    const std::uint64_t digest = mlibs::hash::fnv1a(std::as_bytes(std::span(first)));  // the same number on every platform
    if (parsed->is_flag_set("json"))
        std::println(R"({{"scene":"seek-64x121","seeks":{},"median_us":{:.4f},"p95_us":{:.4f},"same_bits":{},"digest":"{:016x}"}})", seeks, median, p95, same, digest);
    else
        std::println("hanim seek-64x121: a seek {:.3f} µs at the median, {:.3f} µs at p95; the same bits in both orders: {}; digest {:016x}", median, p95, same, digest);
    return same ? 0 : 1;
}
