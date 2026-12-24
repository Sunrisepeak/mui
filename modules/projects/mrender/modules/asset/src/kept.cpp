// mrender.asset: files read once and given to every reader while they stay as they were (asset.cppm's `Readings`).
module mrender.asset;

import std;

namespace mrender::asset {

namespace {

// A file as it is on disk now: its size and time (none: it is not there).
struct Stamp {
    std::filesystem::path           file;
    std::optional<std::uintmax_t>   size;
    std::filesystem::file_time_type when{};
};
Stamp stamp_of(std::filesystem::path file) {
    Stamp out{.file = std::move(file)};
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(out.file, error);
    if (error) return out;
    const auto when = std::filesystem::last_write_time(out.file, error);
    if (error) return out;
    out.size = size, out.when = when;
    return out;
}
bool as_it_was(const Stamp& was) {
    const Stamp now = stamp_of(was.file);
    return now.size == was.size && (!now.size || now.when == was.when);
}
// Written long enough before it was read that another write would have changed its time (what the clocks of file
// systems tell apart).
bool settled(const Stamp& stamp) { return !stamp.size || std::filesystem::file_time_type::clock::now() - stamp.when > std::chrono::seconds(2); }

template <class T>
std::size_t bytes_in(const std::vector<T>& all) { return all.capacity() * sizeof(T); }

// What an `Imported` holds, near enough to bound by: its corners, pictures and keys.
std::size_t bytes_of(const Imported& imported) {
    std::size_t total = sizeof(Imported) + bytes_in(imported.meshes) + bytes_in(imported.materials) + bytes_in(imported.textures) +
                        bytes_in(imported.instances) + bytes_in(imported.placed) + bytes_in(imported.nodes) + bytes_in(imported.animations);
    for (const mlibs::geom::ClusteredMesh& each : imported.meshes) {
        const mlibs::geom::Mesh& mesh = each.mesh;
        total += bytes_in(each.clusters) + bytes_in(mesh.positions) + bytes_in(mesh.normals) + bytes_in(mesh.tangents) + bytes_in(mesh.uvs) +
                 bytes_in(mesh.second_uvs) + bytes_in(mesh.colours) + bytes_in(mesh.joints) + bytes_in(mesh.weights) + bytes_in(mesh.indices);
        for (const mlibs::geom::MorphTarget& target : mesh.targets)
            total += bytes_in(target.positions) + bytes_in(target.normals) + bytes_in(target.tangents);
    }
    for (const mesh::Texture& texture : imported.textures) {
        total += bytes_in(texture.light) + bytes_in(texture.cover) + bytes_in(texture.sizes);
        for (const auto& size : texture.packed.sizes) total += bytes_in(size);
    }
    for (const Animation& animation : imported.animations)
        for (const Channel& channel : animation.channels) total += bytes_in(channel.times) + bytes_in(channel.values);
    return total;
}

}  // namespace

struct Readings::State {
    using Key = std::tuple<std::filesystem::path, bool, std::optional<std::uint32_t>, mesh::Blocks>;
    struct Entry {
        std::shared_ptr<const Imported> made;    // none: being read
        std::vector<Stamp>              files;   // what it was made of, as it was
        std::uint64_t                   read = 0;  // which reading it is: what one that waits for it takes
        std::uint64_t                   asked = 0;
        std::size_t                     bytes = 0;
        bool                            reading = false, sure = false;
    };
    std::mutex              mutex;
    std::condition_variable done;
    std::map<Key, Entry>    entries;
    std::size_t             most = 0, held = 0;
    std::uint64_t           reads = 0, clock = 0;

    // What nobody holds goes, the longest not asked for first, while more than `most` is kept.
    void trim() {
        while (held > most) {
            auto oldest = entries.end();
            for (auto each = entries.begin(); each != entries.end(); ++each)
                if (!each->second.reading && each->second.made.use_count() == 1 && (oldest == entries.end() || each->second.asked < oldest->second.asked))
                    oldest = each;
            if (oldest == entries.end()) return;
            held -= oldest->second.bytes;
            entries.erase(oldest);
        }
    }
};

Readings::Readings(std::size_t most) : state_(std::make_unique<State>()) { state_->most = most; }
Readings::~Readings() = default;

std::uint64_t Readings::reads() const {
    const std::scoped_lock lock(state_->mutex);
    return state_->reads;
}

std::size_t Readings::held() const {
    const std::scoped_lock lock(state_->mutex);
    return state_->held;
}

std::expected<std::shared_ptr<const Imported>, std::string> Readings::gltf(const std::filesystem::path& file, const Shared& how) {
    std::error_code error;
    const std::filesystem::path absolute = std::filesystem::absolute(file, error).lexically_normal();
    const State::Key key{error ? file : absolute, how.optimise, how.scene, how.blocks};
    State& state = *state_;
    std::unique_lock lock(state.mutex);
    for (auto found = state.entries.find(key); found != state.entries.end(); found = state.entries.find(key)) {
        State::Entry& entry = found->second;
        if (entry.reading) {
            // What it gives is this asker's too, however new the file is.
            const std::uint64_t awaited = entry.read;
            state.done.wait(lock, [&] {
                const auto now = state.entries.find(key);
                return now == state.entries.end() || !now->second.reading;
            });
            const auto now = state.entries.find(key);
            if (now != state.entries.end() && now->second.read == awaited) {
                now->second.asked = ++state.clock;
                return now->second.made;
            }
            continue;
        }
        if (entry.sure && std::ranges::all_of(entry.files, as_it_was)) {
            entry.asked = ++state.clock;
            return entry.made;
        }
        state.held -= entry.bytes;
        state.entries.erase(found);
        break;
    }
    const std::uint64_t mine = ++state.reads;
    state.entries[key] = {.read = mine, .reading = true};
    lock.unlock();
    // Each file is looked at before it is read, so that a write while it is read is seen the next time.
    std::vector<Stamp> files{stamp_of(std::get<0>(key))};
    Options options{.optimise = how.optimise, .scene = how.scene, .blocks = how.blocks};
    options.read = [&files, beside = std::get<0>(key).parent_path()](std::string_view name) {
        files.push_back(stamp_of(beside / std::filesystem::path(name)));
        return read_beside(beside, name);
    };
    auto made = gltf_file(std::get<0>(key), std::move(options));
    lock.lock();
    if (!made) {
        state.entries.erase(key);  // asked again, it is read again
        state.done.notify_all();
        return std::unexpected(std::move(made.error()));
    }
    State::Entry& entry = state.entries[key];
    entry.bytes = bytes_of(*made);
    entry.made = std::make_shared<const Imported>(std::move(*made));
    entry.sure = std::ranges::all_of(files, settled);
    entry.files = std::move(files);
    entry.asked = ++state.clock;
    entry.reading = false;
    state.held += entry.bytes;
    std::shared_ptr<const Imported> out = entry.made;
    state.trim();
    state.done.notify_all();
    return out;
}

Readings& readings() {
    static Readings all;
    return all;
}

}  // namespace mrender::asset
